#include "industry/manufacture.h"

#include "common/error.h"
#include "common/utility.h"

#include "industry/industry.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <unordered_set>

using namespace std;

Manufacture::Manufacture(ManufactureFactory* factory, const string& id, const string& name,
	Industry* industry) :
	industry(industry), factory(factory), type(id), name(name) {
	mod = factory->CreateManufacture(id);
	inputCache = nullptr;
	outputCache = nullptr;
	if (!mod) return;

	// 内部cache直接构造，不走mod系统(见storage.md)，categories留空：
	// 物流靠SetAccess/SetProductDemand驱动，不靠Storage::AcceptsCategory()。
	inputCache = new Storage(name + "#input", {}, 0.f);
	outputCache = new Storage(name + "#output", {}, 0.f);

	MOD_CALL(mod, mod->SetTargets());
	// mod给的封顶倍数不可信：不是有限数或不大于1都当不波动，最多10倍。
	outputFluctuation = isfinite(mod->outputFluctuation) ? clamp(mod->outputFluctuation, 1.f, 10.f) : 1.f;
	ComputeRecipe();
}

Manufacture::~Manufacture() {
	delete inputCache;
	delete outputCache;
	if (mod) factory->DestroyManufacture(mod);
}

bool Manufacture::IsValid() const { return mod != nullptr; }

const string& Manufacture::GetName() const { return name; }

Storage* Manufacture::GetInputCache() const { return inputCache; }
Storage* Manufacture::GetOutputCache() const { return outputCache; }

const unordered_map<string, float>& Manufacture::GetIngredientNeeds() const { return ingredients; }

void Manufacture::ComputeRecipe() {
	targets.clear();
	ingredients.clear();
	byproducts.clear();
	byproductsByTarget.clear();

	if (mod->targets.empty()) {
		inputCache->SetCapacity(0.f);
		outputCache->SetCapacity(0.f);
		return;
	}

	unordered_set<string> targetTypes;
	for (const auto& [target, N] : mod->targets) targetTypes.insert(target);

	// Step1(估算用): 假设全部配置的targets原样满批达成算副产品量，只供Step2判断能覆盖几整批，
	// 不是最终byproducts(最终值见Step1b)。
	unordered_map<string, float> estimatedByproducts;
	for (const auto& [target, N] : mod->targets) {
		Product* p = industry->FindProduct(target);
		if (!p) continue;
		for (const auto& [bp, ratePerBatch] : p->GetByproducts()) {
			estimatedByproducts[bp] += ratePerBatch * N;
		}
	}

	// Step2: 副产物覆盖抵消，把"净目标批次数"降成整数。
	for (const auto& [target, N] : mod->targets) {
		Product* p = industry->FindProduct(target);
		if (!p || p->GetBatchSize() <= 0.f) continue;
		float coverage = estimatedByproducts.count(target) ? estimatedByproducts.at(target) : 0.f;
		int coveredBatches = static_cast<int>(floor(coverage / p->GetBatchSize()));
		int activeN = max(0, N - coveredBatches);
		if (activeN > 0) targets[target] = activeN;
	}

	// Step1b: 按净活跃批次数重算byproducts，并记下每个target各自的贡献(byproductsByTarget)。
	unordered_map<string, float> allByproducts;
	for (const auto& [target, activeN] : targets) {
		Product* p = industry->FindProduct(target);
		if (!p) continue;
		unordered_map<string, float> contribution;
		for (const auto& [bp, ratePerBatch] : p->GetByproducts()) {
			float amount = ratePerBatch * activeN;
			allByproducts[bp] += amount;
			contribution[bp] = amount;
		}
		byproductsByTarget[target] = contribution;
	}

	// Step3: 递归展开原料需求——原料本身也是本工坊某个target时继续展开，否则算作
	// 外部原料，按绝对量累加。
	unordered_map<string, float> rawIngredients;
	function<void(const string&, float)> expand = [&](const string& productType, float absoluteQuantity) {
		Product* p = industry->FindProduct(productType);
		if (!p || p->GetBatchSize() <= 0.f) return;
		float batches = absoluteQuantity / p->GetBatchSize();
		for (const auto& [ingredient, ratePerBatch] : p->GetIngredients()) {
			float need = ratePerBatch * batches;
			if (targetTypes.count(ingredient)) {
				expand(ingredient, need);
			} else {
				rawIngredients[ingredient] += need;
			}
		}
	};
	for (const auto& [target, activeN] : targets) {
		Product* p = industry->FindProduct(target);
		if (!p) continue;
		expand(target, activeN * p->GetBatchSize());
	}

	// Step4: 副产物再次抵消外部原料需求。
	for (const auto& [ingredient, needed] : rawIngredients) {
		float covered = allByproducts.count(ingredient) ? allByproducts.at(ingredient) : 0.f;
		float actual = max(0.f, needed - covered);
		if (actual > 0.f) ingredients[ingredient] = actual;
	}

	byproducts = allByproducts;

	float inputSize = 0.f;
	for (const auto& [type, amount] : ingredients) inputSize += amount;

	float outputSize = 0.f;
	for (const auto& [target, activeN] : targets) {
		Product* p = industry->FindProduct(target);
		if (p) outputSize += activeN * p->GetBatchSize();
	}
	for (const auto& [type, amount] : byproducts) outputSize += amount;

	// 设计一天的量乘当天产能的最大倍数：原料备得齐最好的一天，产出仓也装得下。
	const float maxRatio = MaxRandomExponential(outputFluctuation);
	inputCache->SetCapacity(inputSize * maxRatio);
	outputCache->SetCapacity(outputSize * maxRatio);

	// 原料cache只能放(需求方)，精确product需求=各原料占单日总量的比例；产出cache只能取(供给方)。
	inputCache->SetAccess(false, true);
	vector<pair<string, float>> demand;
	if (inputSize > 0.f) {
		vector<string> types;
		for (const auto& [type, amount] : ingredients) types.push_back(type);
		sort(types.begin(), types.end());
		for (const string& type : types) demand.push_back({ type, ingredients.at(type) / inputSize });
	}
	inputCache->SetProductDemand(demand);
	outputCache->SetAccess(true, false);
}

void Manufacture::SeedOutputCache() {
	for (const auto& [target, activeN] : targets) {
		Product* p = industry->FindProduct(target);
		if (!p) continue;
		float half = floor(activeN * p->GetBatchSize() / 2.f);
		if (half > 0.f) outputCache->Input(target, half);
	}
}

void Manufacture::WorkAccount() {
	lastProduced.clear();
	for (const auto& [target, batches] : pendingProduction) {
		if (batches <= 0) continue;
		auto targetIt = targets.find(target);
		if (targetIt == targets.end() || targetIt->second <= 0) continue;

		Product* p = industry->FindProduct(target);
		if (!p) continue;

		float actualRatio = static_cast<float>(batches) / static_cast<float>(targetIt->second);
		outputCache->Input(target, batches * p->GetBatchSize());
		lastProduced[target] += batches * p->GetBatchSize();

		auto contribIt = byproductsByTarget.find(target);
		if (contribIt != byproductsByTarget.end()) {
			for (const auto& [bp, fullAmount] : contribIt->second) {
				outputCache->Input(bp, fullAmount * actualRatio);
				lastProduced[bp] += fullAmount * actualRatio;
			}
		}
	}

	pendingProduction.clear();
}

void Manufacture::ComputeBatchConsumption(const unordered_map<string, int>& batches,
	unordered_map<string, float>& needs, float& outputAmount) const {
	needs.clear();
	outputAmount = 0.f;
	if (!mod || batches.empty()) return;

	// targetTypes和ComputeRecipe一致：配置里出现过的target都算内部可展开的产品，
	// 即使它当天被副产品完全抵消、activeN为0。
	unordered_set<string> targetTypes;
	for (const auto& [target, N] : mod->targets) targetTypes.insert(target);

	unordered_map<string, float> rawIngredients;
	unordered_map<string, float> producedByproducts;
	function<void(const string&, float)> expand = [&](const string& productType, float absoluteQuantity) {
		Product* p = industry->FindProduct(productType);
		if (!p || p->GetBatchSize() <= 0.f) return;
		float requiredBatches = absoluteQuantity / p->GetBatchSize();
		for (const auto& [ingredient, ratePerBatch] : p->GetIngredients()) {
			float need = ratePerBatch * requiredBatches;
			if (targetTypes.count(ingredient)) {
				expand(ingredient, need);
			}
			else {
				rawIngredients[ingredient] += need;
			}
		}
	};
	for (const auto& [target, batchesCount] : batches) {
		if (batchesCount <= 0) continue;
		Product* p = industry->FindProduct(target);
		if (!p || p->GetBatchSize() <= 0.f) continue;
		float quantity = batchesCount * p->GetBatchSize();
		outputAmount += quantity;
		for (const auto& [bp, ratePerBatch] : p->GetByproducts()) {
			float amount = ratePerBatch * batchesCount;
			producedByproducts[bp] += amount;
			outputAmount += amount;
		}
		expand(target, quantity);
	}

	// 和ComputeRecipe的Step4一致：副产品只抵消外部原料，不抵消内部target的展开量。
	for (const auto& [ingredient, needed] : rawIngredients) {
		float covered = producedByproducts.count(ingredient) ? producedByproducts.at(ingredient) : 0.f;
		float actual = max(0.f, needed - covered);
		if (actual > 0.f) needs[ingredient] = actual;
	}
}

void Manufacture::StartProduce(float capacityRatio) {
	if (targets.empty()) return;
	if (!(capacityRatio > 0.f)) { // 今天不产(系数正好是0)
		pendingProduction.clear();
		return;
	}

	// 原料限制：按所有原料里最紧张的那个比例整体限制全部target（不按target分摊，见manufacture.md待办）。
	float materialRatio = 1.f;
	for (const auto& [ingredient, standard] : ingredients) {
		if (standard <= 0.f) continue;
		float have = inputCache->GetAmount(ingredient);
		materialRatio = min(materialRatio, max(0.f, have / (standard * capacityRatio)));
	}

	float outputStandard = 0.f;
	for (const auto& [target, activeN] : targets) {
		Product* p = industry->FindProduct(target);
		if (p) outputStandard += activeN * p->GetBatchSize();
	}
	for (const auto& [type, amount] : byproducts) outputStandard += amount;
	outputStandard *= capacityRatio;

	float spaceRatio = 1.f;
	if (outputStandard > 0.f) {
		spaceRatio = max(0.f, min(1.f, outputCache->GetSpace() / outputStandard));
	}

	float overallRatio = min(materialRatio, spaceRatio);

	pendingProduction.clear();
	unordered_map<string, int> actualBatchesByTarget;
	vector<string> sortedTargets;
	for (const auto& [target, activeN] : targets) {
		sortedTargets.push_back(target);
	}
	sort(sortedTargets.begin(), sortedTargets.end());
	for (const string& target : sortedTargets) {
		int activeN = targets.at(target);
		int actualBatches = static_cast<int>(floor(activeN * capacityRatio * overallRatio));
		actualBatches = max(0, actualBatches);
		if (actualBatches > 0) actualBatchesByTarget[target] = actualBatches;
	}

	// 连续比例只用来决定候选批数；原料是真正的整数批数生产，必须按这批实际能产出的
	// 成品/副产品重新计算净外部需求。先按候选批数检查库存和产出空间，不够就按当前
	// 完成比例从高到低减一批（同比例按target名），循环到可行；这避免一边按扁平的
	// overallRatio扣原料、一边逐target向下取整导致扣多/扣少。
	unordered_map<string, float> actualNeeds;
	float actualOutputAmount = 0.f;
	while (!actualBatchesByTarget.empty()) {
		ComputeBatchConsumption(actualBatchesByTarget, actualNeeds, actualOutputAmount);
		bool feasible = true;
		for (const auto& [ingredient, need] : actualNeeds) {
			if (need > inputCache->GetAmount(ingredient) + 1e-4f) {
				feasible = false;
				break;
			}
		}
		if (actualOutputAmount > outputCache->GetSpace() + 1e-4f) feasible = false;
		if (feasible) break;

		string reduceTarget;
		float bestFillRatio = -1.f;
		for (const string& target : sortedTargets) {
			auto it = actualBatchesByTarget.find(target);
			if (it == actualBatchesByTarget.end() || it->second <= 0) continue;
			float fillRatio = static_cast<float>(it->second) / static_cast<float>(targets.at(target));
			if (reduceTarget.empty() || fillRatio > bestFillRatio + 1e-6f) {
				reduceTarget = target;
				bestFillRatio = fillRatio;
			}
		}
		if (reduceTarget.empty()) break;
		if (--actualBatchesByTarget[reduceTarget] <= 0) actualBatchesByTarget.erase(reduceTarget);
	}

	if (actualBatchesByTarget.empty()) actualNeeds.clear();
	pendingProduction = actualBatchesByTarget;
	// 预扣的是上面这组分批实际需要的净外部原料，WorkAccount会按同一组分批结算成品和副产品。
	for (const auto& [ingredient, consume] : actualNeeds) {
		if (consume > 0.f) inputCache->Output(ingredient, consume);
	}
}
