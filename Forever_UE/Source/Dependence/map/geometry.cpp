#include "geometry.h"

#include <cmath>
#include <cctype>
#include <string>
#include <vector>
#include <algorithm>


using namespace std;

namespace {
	// 地址是空格分隔的字符串：路名里有任何空白，后续按 token 解析时会把一条路名拆成多段，
	// 整条路上的地址都会查不到。路名刚构造时直接报数据错误，不静默接受一个查不到的地址。
	void ValidateRoadName(const string& name) {
		if (name.empty()) THROW_EXCEPTION(DataException, "道路名称不能为空");
		for (unsigned char c : name) {
			if (std::isspace(c)) THROW_EXCEPTION(DataException, "道路名称不能包含空白字符，否则地址无法按空格解析: \"" + name + "\"");
		}
	}
}

int Node::count = 0;

Node::Node(string category, float x, float y, float z) :
	id(count++),
	posX(x),
	posY(y),
	posZ(z),
	category(category) {

}

Node::Node(float x, float y, float z) :
	id(-1),
	posX(x),
	posY(y),
	posZ(z) {
}

Node Node::MakeGeometryPoint(float x, float y, float z) {
	return Node(x, y, z);
}

Node::~Node() {

}

int Node::GetId() const {
	return id;
}

float Node::GetX() const {
	return posX;
}

float Node::GetY() const {
	return posY;
}

float Node::GetZ() const {
	return posZ;
}

string Node::GetCategory() const {
	return category;
}

int Node::GetCount() {
	return count;
}

void Node::SetCount(int c) {
	count = c;
}

Node::Node(const Node& other) :
	id(other.id),
	posX(other.posX),
	posY(other.posY),
	posZ(other.posZ),
	category(other.category) {
	if(count <= other.id) {
		count = other.id + 1;
	}
}

Node& Node::operator=(const Node& other) {
	if (this != &other) {
		posX = other.posX;
		posY = other.posY;
		posZ = other.posZ;
		id = other.id;
		category = other.category;	
		if (count <= other.id) {
			count = other.id + 1;
		}
	}
	return *this;
}

static int Binomial(int n, int k) {
	if (k < 0 || k > n) return 0;
	if (k == 0 || k == n) return 1;
	long long result = 1;
	for (int i = 1; i <= k; i++) {
		result = result * (n - i + 1) / i;
	}
	return static_cast<int>(result);
}

static double Bernstein(int n, int i, double t) {
	return Binomial(n, i) * pow(t, i) * pow(1.0 - t, n - i);
}

static double BernsteinDerivative(int n, int i, double t) {
	double left = (i > 0) ? Bernstein(n - 1, i - 1, t) : 0.0;
	double right = (i < n) ? Bernstein(n - 1, i, t) : 0.0;
	return n * (left - right);
}

// 按原始Bezier多项式参数u（非弧长）计算连线上一点坐标，供弧长参数化内部采样使用
static void EvaluateBezierPoint(const vector<pair<Node*, float>>& allPoints, int m, double u, double& x, double& y, double& z) {
	double sumWeight = 0.0;
	x = 0.0;
	y = 0.0;
	z = 0.0;
	for (int i = 0; i <= m; i++) {
		double B = Bernstein(m, i, u);
		double w = allPoints[i].second;
		sumWeight += B * w;
		x += B * w * allPoints[i].first->GetX();
		y += B * w * allPoints[i].first->GetY();
		z += B * w * allPoints[i].first->GetZ();
	}
	if (sumWeight != 0.0) {
		x /= sumWeight;
		y /= sumWeight;
		z /= sumWeight;
	}
}

Connection::Connection(Node n1, Node n2, float begin, float end) :
	begin(begin),
	end(end),
	beginVertex(new Node(n1)),
	endVertex(new Node(n2)),
	controlVertices(),
	arcLengthCache() {

}

Connection::Connection(const Connection& other) :
	begin(other.begin),
	end(other.end),
	beginVertex(new Node(*other.beginVertex)),
	endVertex(new Node(*other.endVertex)),
	controlVertices(),
	arcLengthCache(other.arcLengthCache) {
	for (auto& [node, weight] : other.controlVertices) {
		controlVertices.emplace_back(new Node(*node), weight);
	}
}

Connection& Connection::operator=(const Connection& other) {
	if (this != &other) {
		delete beginVertex;
		delete endVertex;
		for (auto& [node, _] : controlVertices) {
			delete node;
		}
		controlVertices.clear();

		begin = other.begin;
		end = other.end;
		beginVertex = new Node(*other.beginVertex);
		endVertex = new Node(*other.endVertex);
		for (auto& [node, weight] : other.controlVertices) {
			controlVertices.emplace_back(new Node(*node), weight);
		}
		arcLengthCache = other.arcLengthCache;
	}
	return *this;
}

Connection::~Connection() {
	delete beginVertex;
	delete endVertex;
	for (auto& [node, _] : controlVertices) {
		delete node;
	}
}

void Connection::AddControls(vector<pair<Node, float>> controls) {
	for (auto& [node, weight] : controls) {
		controlVertices.emplace_back(new Node(node), weight);
	}
	arcLengthCache.clear();
}

// 按弧长比例f反查Bezier多项式参数u,使f按物理距离线性变化;弧长表首次调用惰性建好并缓存到arcLengthCache
double Connection::ResolveArcLengthParam(const vector<pair<Node*, float>>& allPoints, int m, float f) const {
	constexpr int SAMPLES = 128;
	if (arcLengthCache.empty()) {
		arcLengthCache.resize(SAMPLES + 1);
		double prevX, prevY, prevZ;
		EvaluateBezierPoint(allPoints, m, 0.0, prevX, prevY, prevZ);
		arcLengthCache[0] = 0.0;
		for (int i = 1; i <= SAMPLES; i++) {
			double u = static_cast<double>(i) / SAMPLES;
			double x, y, z;
			EvaluateBezierPoint(allPoints, m, u, x, y, z);
			double dx = x - prevX, dy = y - prevY, dz = z - prevZ;
			arcLengthCache[i] = arcLengthCache[i - 1] + sqrt(dx * dx + dy * dy + dz * dz);
			prevX = x;
			prevY = y;
			prevZ = z;
		}
	}

	double targetLength = f * arcLengthCache[SAMPLES];
	int lo = 0, hi = SAMPLES;
	while (lo < hi - 1) {
		int mid = (lo + hi) / 2;
		if (arcLengthCache[mid] < targetLength) lo = mid;
		else hi = mid;
	}
	double lenLo = arcLengthCache[lo], lenHi = arcLengthCache[hi];
	double ratio = (lenHi > lenLo) ? (targetLength - lenLo) / (lenHi - lenLo) : 0.0;
	return (lo + ratio) / SAMPLES;
}

vector<pair<Node, float>> Connection::GetControls() const {
	vector<pair<Node, float>> result;
	for (auto& [node, weight] : controlVertices) {
		result.emplace_back(*node, weight);
	}
	return result;
}

bool Connection::operator==(const Connection& other) const {
	return beginVertex->GetId() == other.beginVertex->GetId() &&
		endVertex->GetId() == other.endVertex->GetId();
}

Node Connection::GetStart() const {
	return *beginVertex;
}

Node Connection::GetEnd() const {
	return *endVertex;
}

Node Connection::GetPoint(float f) const {
	if (f < 0.f || f > 1.f) {
		debugf(DebugLevel::Warning, "Bizier query position out of [0, 1].\n");
		if (f < 0.f) f = 0.f;
		if (f > 1.f) f = 1.f;
	}

	float x1 = beginVertex->GetX();
	float y1 = beginVertex->GetY();
	float z1 = beginVertex->GetZ();
	float x2 = endVertex->GetX();
	float y2 = endVertex->GetY();
	float z2 = endVertex->GetZ();

	if (controlVertices.empty()) {
		float x = x1 + f * (x2 - x1);
		float y = y1 + f * (y2 - y1);
		float z = z1 + f * (z2 - z1);
		return Node::MakeGeometryPoint(x, y, z);
	}
	else {
		int n = static_cast<int>(controlVertices.size());
		vector<pair<Node*, float>> allPoints;
		allPoints.reserve(n + 2);
		allPoints.emplace_back(beginVertex, 1.0f);
		for (auto& p : controlVertices) {
			allPoints.push_back(p);
		}
		allPoints.emplace_back(endVertex, 1.0f);

		int m = static_cast<int>(allPoints.size()) - 1;
		double u = ResolveArcLengthParam(allPoints, m, f);
		double sumWeight = 0.0;
		double x = 0.0, y = 0.0, z = 0.0;

		for (int i = 0; i <= m; i++) {
			double B = Bernstein(m, i, u);
			double w = allPoints[i].second;
			sumWeight += B * w;
			x += B * w * allPoints[i].first->GetX();
			y += B * w * allPoints[i].first->GetY();
			z += B * w * allPoints[i].first->GetZ();
		}

		if (sumWeight != 0.0) {
			x /= sumWeight;
			y /= sumWeight;
			z /= sumWeight;
		}
		return Node::MakeGeometryPoint(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
	}
}

void Connection::GetTangent(float f, float& dx, float& dy, float& dz) const {
	if (f < 0.f || f > 1.f) {
		debugf(DebugLevel::Warning, "Bizier query position out of [0, 1].\n");
		if (f < 0.f) f = 0.f;
		if (f > 1.f) f = 1.f;
	}

	float x1 = beginVertex->GetX();
	float y1 = beginVertex->GetY();
	float z1 = beginVertex->GetZ();
	float x2 = endVertex->GetX();
	float y2 = endVertex->GetY();
	float z2 = endVertex->GetZ();

	if (controlVertices.empty()) {
		dx = x2 - x1;
		dy = y2 - y1;
		dz = z2 - z1;
	}
	else {
		int n = static_cast<int>(controlVertices.size());
		vector<pair<Node*, float>> allPoints;
		allPoints.reserve(n + 2);
		allPoints.emplace_back(beginVertex, 1.0f);
		for (auto& p : controlVertices) {
			allPoints.push_back(p);
		}
		allPoints.emplace_back(endVertex, 1.0f);

		int m = static_cast<int>(allPoints.size()) - 1;
		double u = ResolveArcLengthParam(allPoints, m, f);
		double sumWeight = 0.0, sumWeightDeriv = 0.0;
		double x = 0.0, y = 0.0, z = 0.0;
		double xDeriv = 0.0, yDeriv = 0.0, zDeriv = 0.0;

		for (int i = 0; i <= m; i++) {
			double B = Bernstein(m, i, u);
			double Bd = BernsteinDerivative(m, i, u);
			double w = allPoints[i].second;
			sumWeight += B * w;
			sumWeightDeriv += Bd * w;
			x += B * w * allPoints[i].first->GetX();
			y += B * w * allPoints[i].first->GetY();
			z += B * w * allPoints[i].first->GetZ();
			xDeriv += Bd * w * allPoints[i].first->GetX();
			yDeriv += Bd * w * allPoints[i].first->GetY();
			zDeriv += Bd * w * allPoints[i].first->GetZ();
		}

		// 有理Bezier曲线导数由商法则给出：(N'D - ND') / D^2
		if (sumWeight != 0.0) {
			dx = static_cast<float>((xDeriv * sumWeight - x * sumWeightDeriv) / (sumWeight * sumWeight));
			dy = static_cast<float>((yDeriv * sumWeight - y * sumWeightDeriv) / (sumWeight * sumWeight));
			dz = static_cast<float>((zDeriv * sumWeight - z * sumWeightDeriv) / (sumWeight * sumWeight));
		}
		else {
			dx = dy = dz = 0.f;
		}
	}
}

static float ComputeLength(const Connection& connection, float t1, float t2, int segments = 16) {
	if (t1 == t2) return 0.0f;
	if (t1 > t2) swap(t1, t2);
	float step = (t2 - t1) / segments;
	float length = 0.0f;
	Node prev = connection.GetPoint(t1);
	for (int i = 1; i <= segments; i++) {
		float t = t1 + i * step;
		Node curr = connection.GetPoint(t);
		float dx = curr.GetX() - prev.GetX();
		float dy = curr.GetY() - prev.GetY();
		float dz = curr.GetZ() - prev.GetZ();
		length += sqrt(dx * dx + dy * dy + dz * dz);
		prev = curr;
	}
	return length;
}

float Connection::CalcDistance() const {
	return ComputeLength(*this, begin, end);
}

float Connection::CalcDistance(float f1, float f2) const {
	return ComputeLength(*this, f1, f2);
}

void Connection::WarmArcLengthCache() const {
	if (controlVertices.empty() || !arcLengthCache.empty()) return;
	vector<pair<Node*, float>> allPoints;
	allPoints.reserve(controlVertices.size() + 2);
	allPoints.emplace_back(beginVertex, 1.0f);
	for (auto& p : controlVertices) allPoints.push_back(p);
	allPoints.emplace_back(endVertex, 1.0f);
	ResolveArcLengthParam(allPoints, static_cast<int>(allPoints.size()) - 1, 0.f);
}

Intersection::Intersection(float x, float y, float z) : Node("roadnet", x, y, z) {

}

Intersection::Intersection(const Node& node) : Node(node) {

}

Intersection::Intersection(const Intersection& other) : Node(other), signal(other.signal) {

}

Intersection& Intersection::operator=(const Intersection& other) {
	Node::operator=(other);
	signal = other.signal;
	return *this;
}

bool Intersection::HasSignal() const {
	return signal;
}

void Intersection::SetSignal(bool enabled) {
	signal = enabled;
}

Intersection::~Intersection() {

}

Road::Road(string name, Node n1, Node n2, string mesh, float unit, float begin, float end) :
	Connection(n1, n2, begin, end),
	name(name),
	mesh(mesh),
	unit(unit) {
	ValidateRoadName(name);

}

Road::Road(const Connection& connection, string name, string mesh, float unit) :
	Connection(connection),
	name(name),
	mesh(mesh),
	unit(unit) {
	ValidateRoadName(name);

}

Road::Road(const Road& other) :
	Connection(other),
	name(other.name),
	mesh(other.mesh),
	unit(other.unit),
	sidewalkFreeMesh{ other.sidewalkFreeMesh[0], other.sidewalkFreeMesh[1] },
	vehicleLanes{ other.vehicleLanes[0], other.vehicleLanes[1] },
	parkingLanes{ other.parkingLanes[0], other.parkingLanes[1] },
	pedestrianLanes{ other.pedestrianLanes[0], other.pedestrianLanes[1] },
	openings(other.openings),
	isPathRoad(other.isPathRoad),
	setbacks{ other.setbacks[0], other.setbacks[1] } {

}

Road& Road::operator=(const Road& other) {
	if (this != &other) {
		Connection::operator=(other);
		name = other.name;
		mesh = other.mesh;
		unit = other.unit;
		sidewalkFreeMesh[0] = other.sidewalkFreeMesh[0];
		sidewalkFreeMesh[1] = other.sidewalkFreeMesh[1];
		vehicleLanes[0] = other.vehicleLanes[0];
		vehicleLanes[1] = other.vehicleLanes[1];
		parkingLanes[0] = other.parkingLanes[0];
		parkingLanes[1] = other.parkingLanes[1];
		pedestrianLanes[0] = other.pedestrianLanes[0];
		pedestrianLanes[1] = other.pedestrianLanes[1];
		openings = other.openings;
		isPathRoad = other.isPathRoad;
		setbacks[0] = other.setbacks[0];
		setbacks[1] = other.setbacks[1];
	}
	return *this;
}

Road::~Road() {

}

string Road::GetName() const {
	return name;
}

string Road::GetMesh() const {
	return mesh;
}

float Road::GetUnit() const {
	return unit;
}

void Road::AddVehicleLane(int side, float width) {
	if (side != 0 && side != 1) return;
	vehicleLanes[side].push_back(width);
}

const vector<float>& Road::GetVehicleLanes(int side) const {
	static const vector<float> empty;
	if (side != 0 && side != 1) return empty;
	return vehicleLanes[side];
}

void Road::AddParkingLane(int side, float width) {
	if (side != 0 && side != 1) return;
	parkingLanes[side].push_back(width);
}

const vector<float>& Road::GetParkingLanes(int side) const {
	static const vector<float> empty;
	if (side != 0 && side != 1) return empty;
	return parkingLanes[side];
}

void Road::AddPedestrianLane(int side, float width) {
	if (side != 0 && side != 1) return;
	pedestrianLanes[side].push_back(width);
}

const vector<float>& Road::GetPedestrianLanes(int side) const {
	static const vector<float> empty;
	if (side != 0 && side != 1) return empty;
	return pedestrianLanes[side];
}

void Road::SetSidewalkFreeMesh(int side, const string& meshPath) {
	if (side != 0 && side != 1) return;
	sidewalkFreeMesh[side] = meshPath;
}

string Road::GetSidewalkFreeMesh(int side) const {
	if (side != 0 && side != 1) return string();
	return sidewalkFreeMesh[side];
}

void Road::AddOpening(const RoadOpening& opening) {
	openings.push_back(opening);
}

const vector<RoadOpening>& Road::GetOpenings() const {
	return openings;
}

bool Road::RemoveOpening(float t, bool isVehicle) {
	for (size_t i = 0; i < openings.size(); i++) {
		if (openings[i].isVehicle == isVehicle && fabsf(openings[i].t - t) < 1e-5f) {
			openings.erase(openings.begin() + i);
			return true;
		}
	}
	return false;
}

void Road::SetPathRoad(bool isPath) {
	isPathRoad = isPath;
}

bool Road::IsPathRoad() const {
	return isPathRoad;
}

void Road::SetSetback(bool atStart, float value) {
	setbacks[atStart ? 0 : 1] = max(value, 0.f);
}

float Road::GetSetback(bool atStart) const {
	return setbacks[atStart ? 0 : 1];
}

float Road::GetSideWidth(int side) const {
	if (side != 0 && side != 1) return 0.f;
	float sum = 0.f;
	for (float w : vehicleLanes[side]) sum += w;
	for (float w : parkingLanes[side]) sum += w;
	for (float w : pedestrianLanes[side]) sum += w;
	return sum;
}

float Road::GetTotalWidth() const {
	return GetSideWidth(0) + GetSideWidth(1);
}

Quad::Quad() :
	posX(0.f),
	posY(0.f),
	sizeX(0.f),
	sizeY(0.f),
	acreage(0.f) {

}

Quad::Quad(float x, float y, float w, float h) :
	posX(x),
	posY(y),
	sizeX(w),
	sizeY(h),
	acreage(w * h * ACREAGE_SCALE_FACTOR) {

}

Quad::~Quad() {

}

float Quad::GetPosX() const {
	return posX;
}

void Quad::SetPosX(float x) {
	posX = x;
}

float Quad::GetPosY() const {
	return posY;
}

void Quad::SetPosY(float y) {
	posY = y;
}

float Quad::GetSizeX() const {
	return sizeX;
}

void Quad::SetSizeX(float w) {
	sizeX = w;
}

float Quad::GetSizeY() const {
	return sizeY;
}

void Quad::SetSizeY(float h) {
	sizeY = h;
}

float Quad::GetLeft() const {
	return posX - sizeX / 2.f;
}

float Quad::GetRight() const {
	return posX + sizeX / 2.f;
}

float Quad::GetBottom() const {
	return posY - sizeY / 2.f;
}

float Quad::GetTop() const {
	return posY + sizeY / 2.f;
}

void Quad::SetVertices(float x1, float y1, float x2, float y2) {
	if (x1 > x2) {
		swap(x1, x2);
	}
	if (y1 > y2) {
		swap(y1, y2);
	}

	posX = (x1 + x2) / 2.f;
	posY = (y1 + y2) / 2.f;
	sizeX = x2 - x1;
	sizeY = y2 - y1;
	acreage = sizeX * sizeY * ACREAGE_SCALE_FACTOR;
}

void Quad::SetPosition(float x, float y, float w, float h) {
	posX = x;
	posY = y;
	sizeX = w;
	sizeY = h;
	acreage = sizeX * sizeY * ACREAGE_SCALE_FACTOR;
}

float Quad::GetAcreage() const {
	return acreage;
}

void Quad::SetAcreage(float a) {
	acreage = a;
}

Lot::Lot() :
	Quad(),
	rotation(0.f),
	area(AREA_NONE) {

}

Lot::Lot(float x, float y, float w, float h, float r) :
	Quad(x, y, w, h),
	rotation(r),
	area(AREA_NONE) {

}

Lot::Lot(Node n1, Node n2, Node n3, vector<float> margin, const unordered_map<int, Road*>& boundary) :
	Quad(),
	rotation(0.f),
	area(AREA_NONE) {
	SetPosition(n1, n2, n3, margin);
	for (const auto& [direction, road] : boundary) {
		SetBoundaryRoad(direction, road);
	}
}

Lot::Lot(Node n1, Node n2, Node n3, Node n4, vector<float> margin, const unordered_map<int, Road*>& boundary) :
	Quad(),
	rotation(0.f),
	area(AREA_NONE) {
	SetPosition(n1, n2, n3, n4, margin);
	for (const auto& [direction, road] : boundary) {
		SetBoundaryRoad(direction, road);
	}
}

Lot::~Lot() {
	for (Lot* free : freeLots) {
		delete free;
	}
	for (const PathRoadLink& link : pathRoadLinks) {
		delete link.road;
	}
}

float Lot::GetRotation() const {
	return rotation;
}

float Lot::GetZ() const {
	return z;
}

void Lot::SetZ(float height) {
	z = height;
}

void Lot::SetRotation(float r) {
	rotation = r;
}

AREA_TYPE Lot::GetArea() const {
	return area;
}

void Lot::SetArea(AREA_TYPE a) {
	area = a;
}

pair<float, float> Lot::GetVertex(int idx) const {
	if (idx < 0 || idx > 3) {
		THROW_EXCEPTION(InternalException, "Block vertex out of range [0, 3].\n");
	}

	float hx = sizeX / 2.0f;
	float hy = sizeY / 2.0f;
	float c = cos(rotation);
	float s = sin(rotation);

	switch (idx) {
	case 0: // 左上
		return { posX - hx * c + hy * s, posY - hx * s - hy * c };
	case 1: // 右上
		return { posX + hx * c + hy * s, posY + hx * s - hy * c };
	case 2: // 右下
		return { posX + hx * c - hy * s, posY + hx * s + hy * c };
	case 3: // 左下
		return { posX - hx * c - hy * s, posY - hx * s + hy * c };
	default:
		return { 0.f, 0.f };
	}
}

pair<float, float> Lot::GetPosition(float x, float y) const {
	float cosR = cos(rotation);
	float sinR = sin(rotation);

	float relativeX = x - sizeX / 2.0f;
	float relativeY = y - sizeY / 2.0f;

	float rotatedX = relativeX * cosR - relativeY * sinR;
	float rotatedY = relativeX * sinR + relativeY * cosR;

	return { posX + rotatedX, posY + rotatedY };
}

void Lot::SetPosition(Node n1, Node n2, Node n3, const vector<float>& margin) {
	if (margin.size() != 4) {
		THROW_EXCEPTION(DataException, "Block must have 4 margins.\n");
	}
	z = (n1.GetZ() + n2.GetZ() + n3.GetZ()) / 3.f;

	float x1 = n1.GetX(), y1 = n1.GetY();
	float x2 = n2.GetX(), y2 = n2.GetY();
	float x3 = n3.GetX(), y3 = n3.GetY();

	// 向量 u = p2 - p1, v = p3 - p2
	float ux = x2 - x1, uy = y2 - y1;
	float vx = x3 - x2, vy = y3 - y2;

	// 检查垂直
	float dot = ux * vx + uy * vy;
	const float eps = 1e-5f;
	if (abs(dot) > eps) {
		THROW_EXCEPTION(DataException, "Block edges are not perpendicular.\n");
	}

	// 计算尺寸
	float sx = sqrt(ux * ux + uy * uy);
	float sy = sqrt(vx * vx + vy * vy);

	// 应用边距。中心偏移要按原始边长把u/v归一化(偏移量=(两侧边距差)/2)，不能除缩小后的sx/sy，
	// 否则两侧边距不等时(比如一边是宽路一边是窄路)偏移被放大，lot边缘离路差一小段。
	const float fullX = sx, fullY = sy;
	sx -= margin[1] + margin[3];
	sy -= margin[0] + margin[2];

	// 计算中心点：p1 和 p3 的对角线中心，加上边距偏移
	float cx = (x1 + x3) / 2.0f
		+ (margin[3] - margin[1]) * ux / (2.0f * fullX)
		+ (margin[2] - margin[0]) * vx / (2.0f * fullY);
	float cy = (y1 + y3) / 2.0f
		+ (margin[3] - margin[1]) * uy / (2.0f * fullX)
		+ (margin[2] - margin[0]) * vy / (2.0f * fullY);

	// 计算旋转角度（p1p2 与 x 轴夹角）
	float rot = atan2(uy, ux);

	// 更新成员变量
	posX = cx;
	posY = cy;
	sizeX = sx;
	sizeY = sy;
	rotation = rot;
	acreage = sx * sy * ACREAGE_SCALE_FACTOR;
}

void Lot::AddAddress(const string& road, int index) {
	addresses.emplace_back(road, index);
}

const vector<pair<string, int>>& Lot::GetAddresses() const {
	return addresses;
}

string Lot::GetAddress() const {
	if (addresses.empty()) return "";
	return addresses[0].first + " " + to_string(addresses[0].second);
}

void Lot::SetBoundaryRoad(int direction, Road* road) {
	boundaryRoads[direction] = road;
}

Road* Lot::GetBoundaryRoad(int direction) const {
	auto it = boundaryRoads.find(direction);
	return it != boundaryRoads.end() ? it->second : nullptr;
}

const unordered_map<int, Road*>& Lot::GetBoundaryRoads() const {
	return boundaryRoads;
}

void Lot::SetPosition(Node n1, Node n2, Node n3, Node n4, const vector<float>& margin) {
	if (margin.size() != 4) {
		THROW_EXCEPTION(DataException, "Block must have 4 margins.\n");
	}
	z = (n1.GetZ() + n2.GetZ() + n3.GetZ() + n4.GetZ()) / 4.f;

	vector<Node> nodes = { n1, n2, n3, n4 };

	// 计算中心点
	float cx = 0.0f, cy = 0.0f;
	for (const auto& node : nodes) {
		cx += node.GetX();
		cy += node.GetY();
	}
	cx /= 4.0f;
	cy /= 4.0f;

	// 按顺时针排序
	sort(nodes.begin(), nodes.end(),
		[cx, cy](const Node& a, const Node& b) {
			return atan2(a.GetY() - cy, a.GetX() - cx) >
				atan2(b.GetY() - cy, b.GetX() - cx);
		});

	// 检查矩形条件
	const float eps = 1e-2f;

	// 计算四个边向量
	float u1x = nodes[1].GetX() - nodes[0].GetX();
	float u1y = nodes[1].GetY() - nodes[0].GetY();
	float u2x = nodes[2].GetX() - nodes[1].GetX();
	float u2y = nodes[2].GetY() - nodes[1].GetY();
	float u3x = nodes[3].GetX() - nodes[2].GetX();
	float u3y = nodes[3].GetY() - nodes[2].GetY();
	float u4x = nodes[0].GetX() - nodes[3].GetX();
	float u4y = nodes[0].GetY() - nodes[3].GetY();

	// 检查邻边垂直（点积为0）
	float dot1 = u1x * u2x + u1y * u2y;
	float dot2 = u2x * u3x + u2y * u3y;
	float dot3 = u3x * u4x + u3y * u4y;
	float dot4 = u4x * u1x + u4y * u1y;

	// 点积/边长的float误差随坐标和边长增长(大地块+旋转后的坐标)，按边长归一化后再比较
	auto scaled = [eps = 1e-4f](float dot, float ax, float ay, float bx, float by) {
		return abs(dot) > eps * max(1.0f, sqrt((ax * ax + ay * ay) * (bx * bx + by * by)));
	};
	if (scaled(dot1, u1x, u1y, u2x, u2y) || scaled(dot2, u2x, u2y, u3x, u3y) ||
		scaled(dot3, u3x, u3y, u4x, u4y) || scaled(dot4, u4x, u4y, u1x, u1y)) {
		THROW_EXCEPTION(DataException, "Block edges are not perpendicular.\n");
	}

	// 检查对边长度相等
	float len1 = sqrt(u1x * u1x + u1y * u1y);
	float len2 = sqrt(u2x * u2x + u2y * u2y);
	float len3 = sqrt(u3x * u3x + u3y * u3y);
	float len4 = sqrt(u4x * u4x + u4y * u4y);

	if (abs(len1 - len3) > eps * max(1.0f, len1) || abs(len2 - len4) > eps * max(1.0f, len2)) {
		THROW_EXCEPTION(DataException, "Block opposite edges are not equal.\n");
	}

	// 计算尺寸（取相邻两边长度）
	float sx = len1;
	float sy = len2;

	// 计算旋转角度（使用第一条边 nodes[0]->nodes[1]）
	float rot = atan2(u1y, u1x);

	// 应用边距。中心偏移=(两侧边距差)/2，u1/u2是没归一化的边向量，要除原始边长(sx/sy缩小之前的len1/len2)，
	// 不能除缩小后的sx/sy，否则两侧边距不等时偏移被放大，lot边缘离路差一小段。
	sx -= margin[1] + margin[0];
	sy -= margin[2] + margin[3];
	cx += (margin[0] - margin[1]) * u1x / (2.0f * len1)
		+ (margin[3] - margin[2]) * u2x / (2.0f * len2);
	cy += (margin[0] - margin[1]) * u1y / (2.0f * len1)
		+ (margin[3] - margin[2]) * u2y / (2.0f * len2);

	// 更新成员变量
	posX = cx;
	posY = cy;
	sizeX = sx;
	sizeY = sy;
	rotation = rot;
	acreage = sx * sy * ACREAGE_SCALE_FACTOR;
}

namespace {
	// 把一个和reference共享同一个旋转角的世界坐标点，换算成reference本地坐标系下的(x,y)
	// （原点在WEST-NORTH角，和Lot::GetPosition/GetVertex的既有约定一致：局部x=0是WEST、
	// x=sizeX是EAST，局部y=0是NORTH、y=sizeY是SOUTH）。这是GetPosition的逆变换。
	pair<float, float> ToLocal(const Quad& reference, float rotation, float worldX, float worldY) {
		float dx = worldX - reference.GetPosX();
		float dy = worldY - reference.GetPosY();
		float c = cosf(rotation);
		float s = sinf(rotation);
		float relX = dx * c + dy * s;
		float relY = -dx * s + dy * c;
		return { relX + reference.GetSizeX() / 2.f, relY + reference.GetSizeY() / 2.f };
	}

	// 一个子块"可达"当且仅当它至少有一边的边界Road非空——真正的切分总会在分割线上生成一条
	// Road（Lot::SplitWithPath），唯一天生没有Road的边是从顶层Lot继承下来、老工程就没有路的
	// 内部分界边。
	bool HasAnyBoundaryRoad(const Lot* lot) {
		for (int dir = 0; dir < 4; dir++) {
			if (lot->GetBoundaryRoad(dir)) return true;
		}
		return false;
	}

	// 地块最小边长30m(用户2026-12-08定，原来20m)：路网原始地块、请求放置的目标区域、切分出来的子地块
	// (权重填充的二分、RequestPlacement切剩下的地)任一条边小于它都直接不要——原始地块不填建筑、切分切不出来就不切。
	constexpr float MIN_LOT_EXTENT = 3.f;

	// 把世界坐标点(px,py)反投影到road的Start->End直线上，算出近似弧长比例t——按直线而不是
	// 真正的曲线弧长反查，只覆盖小路一般连接的基本走直线的frontage场景，弯道中间开口这次不
	// 精确处理(和这次范围内其余投影计算一致)。
	float ProjectT(const Road* road, float px, float py) {
		Node start = road->GetStart();
		Node end = road->GetEnd();
		float dx = end.GetX() - start.GetX();
		float dy = end.GetY() - start.GetY();
		float lenSq = dx * dx + dy * dy;
		if (lenSq < 1e-9f) return 0.f;
		float t = ((px - start.GetX()) * dx + (py - start.GetY()) * dy) / lenSq;
		return max(0.f, min(1.f, t));
	}
}

Lot::SplitResult Lot::SplitPlain(bool splitAlongX, float splitCoordinate) {
	SplitResult failResult;
	float extent = splitAlongX ? sizeX : sizeY;
	float lowerSize = splitCoordinate;
	float upperSize = extent - splitCoordinate;
	if (lowerSize < MIN_LOT_EXTENT || upperSize < MIN_LOT_EXTENT) {
		return failResult;
	}

	// 方向约定同SplitWithPath：splitAlongX时切割线垂直于X轴，两端落在NORTH/SOUTH边上。
	int endFace1 = splitAlongX ? FACE_NORTH : FACE_WEST;
	int endFace2 = splitAlongX ? FACE_SOUTH : FACE_EAST;
	int lowerKeepFace = splitAlongX ? FACE_WEST : FACE_NORTH;
	int upperKeepFace = splitAlongX ? FACE_EAST : FACE_SOUTH;

	float lowerW, lowerH, upperW, upperH, lowerLocalCX, lowerLocalCY, upperLocalCX, upperLocalCY;
	if (splitAlongX) {
		lowerW = lowerSize; lowerH = sizeY;
		lowerLocalCX = lowerW / 2.f; lowerLocalCY = sizeY / 2.f;
		upperW = upperSize; upperH = sizeY;
		upperLocalCX = splitCoordinate + upperW / 2.f; upperLocalCY = sizeY / 2.f;
	}
	else {
		lowerW = sizeX; lowerH = lowerSize;
		lowerLocalCX = sizeX / 2.f; lowerLocalCY = lowerH / 2.f;
		upperW = sizeX; upperH = upperSize;
		upperLocalCX = sizeX / 2.f; upperLocalCY = splitCoordinate + upperH / 2.f;
	}

	auto [lowerWorldX, lowerWorldY] = GetPosition(lowerLocalCX, lowerLocalCY);
	auto [upperWorldX, upperWorldY] = GetPosition(upperLocalCX, upperLocalCY);
	Lot* lowerLot = new Lot(lowerWorldX, lowerWorldY, lowerW, lowerH, rotation);
	Lot* upperLot = new Lot(upperWorldX, upperWorldY, upperW, upperH, rotation);
	lowerLot->SetZ(z);
	upperLot->SetZ(z);

	Road* endRoad1 = GetBoundaryRoad(endFace1);
	Road* endRoad2 = GetBoundaryRoad(endFace2);
	if (endRoad1) { lowerLot->SetBoundaryRoad(endFace1, endRoad1); upperLot->SetBoundaryRoad(endFace1, endRoad1); }
	if (endRoad2) { lowerLot->SetBoundaryRoad(endFace2, endRoad2); upperLot->SetBoundaryRoad(endFace2, endRoad2); }
	Road* keepRoadLower = GetBoundaryRoad(lowerKeepFace);
	Road* keepRoadUpper = GetBoundaryRoad(upperKeepFace);
	if (keepRoadLower) lowerLot->SetBoundaryRoad(lowerKeepFace, keepRoadLower);
	if (keepRoadUpper) upperLot->SetBoundaryRoad(upperKeepFace, keepRoadUpper);

	SplitResult result;
	result.lowerLot = lowerLot;
	result.upperLot = upperLot;
	return result;
}

Lot::SplitResult Lot::SplitWithPath(bool splitAlongX, float splitCoordinate, const PathLaneSpec& spec) {
	SplitResult failResult;
	float pathWidth = spec.vehicleWidth * 2.f + spec.pedestrianWidth * 2.f;
	float half = pathWidth / 2.f;
	float extent = splitAlongX ? sizeX : sizeY;
	if (splitCoordinate - half < 0.f || splitCoordinate + half > extent) {
		return failResult;
	}

	// 局部坐标系：X轴0=WEST、sizeX=EAST；Y轴0=NORTH、sizeY=SOUTH。splitAlongX时，切割线
	// （一条垂直于X轴、贯穿Y范围的线）两端分别落在NORTH(y=0)和SOUTH(y=sizeY)边上；否则
	// （一条垂直于Y轴、贯穿X范围的线）两端分别落在WEST(x=0)和EAST(x=sizeX)边上。这两个方向
	// 也是切完之后两段都直接继承、不受这次切割影响的边界。
	int endFace1 = splitAlongX ? FACE_NORTH : FACE_WEST;
	int endFace2 = splitAlongX ? FACE_SOUTH : FACE_EAST;
	Road* endRoad1 = GetBoundaryRoad(endFace1);
	Road* endRoad2 = GetBoundaryRoad(endFace2);
	if (!endRoad1 && !endRoad2) {
		return failResult; // 关键设计决策8：两端都没有已有路可连，拒绝产生孤岛小路
	}

	float lx1 = splitAlongX ? splitCoordinate : 0.f;
	float ly1 = splitAlongX ? 0.f : splitCoordinate;
	float lx2 = splitAlongX ? splitCoordinate : sizeX;
	float ly2 = splitAlongX ? sizeY : splitCoordinate;
	auto [wx1, wy1] = GetPosition(lx1, ly1);
	auto [wx2, wy2] = GetPosition(lx2, ly2);

	// 受这次切割影响的一对方向：splitAlongX时是WEST/EAST，否则是NORTH/SOUTH。lower段（局部
	// 坐标较小的一侧）保留原WEST(或NORTH)、新的一侧指向小路；upper段反过来。
	int lowerKeepFace = splitAlongX ? FACE_WEST : FACE_NORTH;
	int upperKeepFace = splitAlongX ? FACE_EAST : FACE_SOUTH;
	int lowerPathFace = splitAlongX ? FACE_EAST : FACE_SOUTH;
	int upperPathFace = splitAlongX ? FACE_WEST : FACE_NORTH;

	float lowerW, lowerH, upperW, upperH, lowerLocalCX, lowerLocalCY, upperLocalCX, upperLocalCY;
	if (splitAlongX) {
		lowerW = splitCoordinate - half;
		lowerH = sizeY;
		lowerLocalCX = lowerW / 2.f;
		lowerLocalCY = sizeY / 2.f;

		upperW = sizeX - (splitCoordinate + half);
		upperH = sizeY;
		upperLocalCX = splitCoordinate + half + upperW / 2.f;
		upperLocalCY = sizeY / 2.f;
	}
	else {
		lowerW = sizeX;
		lowerH = splitCoordinate - half;
		lowerLocalCX = sizeX / 2.f;
		lowerLocalCY = lowerH / 2.f;

		upperW = sizeX;
		upperH = sizeY - (splitCoordinate + half);
		upperLocalCX = sizeX / 2.f;
		upperLocalCY = splitCoordinate + half + upperH / 2.f;
	}

	if (lowerW < MIN_LOT_EXTENT || lowerH < MIN_LOT_EXTENT || upperW < MIN_LOT_EXTENT || upperH < MIN_LOT_EXTENT) {
		return failResult;
	}

	// 小路在这块地的平台高度上(非0高度地块，见GetZ)；两端接大路时导航锚点另取大路在接点的高度。
	Road* pathRoad = new Road("path", Node("path", wx1, wy1, z), Node("path", wx2, wy2, z), "", 0.f);
	pathRoad->SetPathRoad(true);
	pathRoad->AddVehicleLane(0, spec.vehicleWidth);
	pathRoad->AddVehicleLane(1, spec.vehicleWidth);
	pathRoad->AddPedestrianLane(0, spec.pedestrianWidth);
	pathRoad->AddPedestrianLane(1, spec.pedestrianWidth);

	// 两端落点的弧长比例t(直线投影近似),endRoad非空就算:Map::ConnectPathRoad接导航图需要它。
	float endT1 = endRoad1 ? ProjectT(endRoad1, wx1, wy1) : 0.f;
	float endT2 = endRoad2 ? ProjectT(endRoad2, wx2, wy2) : 0.f;

	// 小路接到"大路"(非小路)的那一端给大路标RoadOpening(纯几何/渲染,不碰导航图);
	// 两条小路互接不标。小路只伸向大路的一侧(它所在lot那一侧)：用小路另一端相对大路切线的右手垂线(-ty,tx)
	// 判断是side0还是side1，渲染据此只在这一侧开口。isVehicle此处无消费方,填任意值。
	auto sideOfPathOn = [&](Road* host, float hostT, float fromX, float fromY, float otherX, float otherY) -> bool {
		float tx, ty, tz;
		host->GetTangent(hostT, tx, ty, tz);
		float tl = sqrtf(tx * tx + ty * ty);
		if (tl < 1e-6f) return true;
		float perp0X = -ty / tl, perp0Y = tx / tl;
		return (otherX - fromX) * perp0X + (otherY - fromY) * perp0Y >= 0.f;
		};
	if (endRoad1 && !endRoad1->IsPathRoad()) {
		RoadOpening opening;
		opening.t = endT1;
		opening.width = pathWidth;
		opening.forwardSide = sideOfPathOn(endRoad1, endT1, wx1, wy1, wx2, wy2);
		opening.isVehicle = true;
		endRoad1->AddOpening(opening);
	}
	if (endRoad2 && !endRoad2->IsPathRoad()) {
		RoadOpening opening;
		opening.t = endT2;
		opening.width = pathWidth;
		opening.forwardSide = sideOfPathOn(endRoad2, endT2, wx2, wy2, wx1, wy1);
		opening.isVehicle = true;
		endRoad2->AddOpening(opening);
	}

	auto [lowerWorldX, lowerWorldY] = GetPosition(lowerLocalCX, lowerLocalCY);
	auto [upperWorldX, upperWorldY] = GetPosition(upperLocalCX, upperLocalCY);

	Lot* lowerLot = new Lot(lowerWorldX, lowerWorldY, lowerW, lowerH, rotation);
	Lot* upperLot = new Lot(upperWorldX, upperWorldY, upperW, upperH, rotation);
	lowerLot->SetZ(z);
	upperLot->SetZ(z);

	if (endRoad1) { lowerLot->SetBoundaryRoad(endFace1, endRoad1); upperLot->SetBoundaryRoad(endFace1, endRoad1); }
	if (endRoad2) { lowerLot->SetBoundaryRoad(endFace2, endRoad2); upperLot->SetBoundaryRoad(endFace2, endRoad2); }

	Road* keepRoadLower = GetBoundaryRoad(lowerKeepFace);
	Road* keepRoadUpper = GetBoundaryRoad(upperKeepFace);
	if (keepRoadLower) lowerLot->SetBoundaryRoad(lowerKeepFace, keepRoadLower);
	if (keepRoadUpper) upperLot->SetBoundaryRoad(upperKeepFace, keepRoadUpper);
	lowerLot->SetBoundaryRoad(lowerPathFace, pathRoad);
	upperLot->SetBoundaryRoad(upperPathFace, pathRoad);

	SplitResult result;
	result.lowerLot = lowerLot;
	result.upperLot = upperLot;
	result.pathRoad = pathRoad;
	result.endRoad1 = endRoad1;
	result.endT1 = endT1;
	result.endRoad2 = endRoad2;
	result.endT2 = endT2;
	return result;
}

vector<Lot*>& Lot::GetFreeLots() {
	if (!freeLotsInitialized) {
		freeLotsInitialized = true;
		Lot* self = new Lot(posX, posY, sizeX, sizeY, rotation);
		self->SetZ(z);
		for (auto& [dir, road] : boundaryRoads) {
			self->SetBoundaryRoad(dir, road);
		}
		freeLots.push_back(self);
	}
	return freeLots;
}

float Lot::GetFreeAcreage() {
	float sum = 0.f;
	for (Lot* free : GetFreeLots()) {
		sum += free->GetAcreage();
	}
	return sum;
}

vector<const Lot*> Lot::PeekFreeLots() const {
	if (!freeLotsInitialized) return {};
	return vector<const Lot*>(freeLots.begin(), freeLots.end());
}

bool Lot::RequestPlacement(int direction, float marginStart, float marginEnd, float depth,
	const PathLaneSpec& spec, Quad* outPlaced, unordered_map<int, Road*>* outBoundaryRoads) {

	if (!GetBoundaryRoad(direction)) {
		return false; // 关键设计决策3：方向没有路，直接拒绝
	}

	float targetXMin, targetXMax, targetYMin, targetYMax;
	switch (direction) {
	case FACE_WEST:
		targetXMin = 0.f; targetXMax = depth;
		targetYMin = marginStart; targetYMax = sizeY - marginEnd;
		break;
	case FACE_EAST:
		targetXMin = sizeX - depth; targetXMax = sizeX;
		targetYMin = marginStart; targetYMax = sizeY - marginEnd;
		break;
	case FACE_NORTH:
		targetYMin = 0.f; targetYMax = depth;
		targetXMin = marginStart; targetXMax = sizeX - marginEnd;
		break;
	default: // FACE_SOUTH
		targetYMin = sizeY - depth; targetYMax = sizeY;
		targetXMin = marginStart; targetXMax = sizeX - marginEnd;
		break;
	}
	if (targetXMax - targetXMin < MIN_LOT_EXTENT || targetYMax - targetYMin < MIN_LOT_EXTENT) {
		return false;
	}

	auto [twx1, twy1] = GetPosition(targetXMin, targetYMin);
	auto [twx2, twy2] = GetPosition(targetXMax, targetYMax);

	auto& pool = GetFreeLots();
	for (size_t i = 0; i < pool.size(); i++) {
		Lot* candidate = pool[i];
		auto [lx1, ly1] = ToLocal(*candidate, rotation, twx1, twy1);
		auto [lx2, ly2] = ToLocal(*candidate, rotation, twx2, twy2);
		float lxmin = min(lx1, lx2), lxmax = max(lx1, lx2);
		float lymin = min(ly1, ly2), lymax = max(ly1, ly2);

		const float eps = 1e-2f;
		if (lxmin < -eps || lymin < -eps || lxmax > candidate->GetSizeX() + eps || lymax > candidate->GetSizeY() + eps) {
			continue; // 目标矩形没有完全落在这块自由地里，换下一块
		}

		Lot* working = candidate;
		vector<Lot*> survivors;
		bool ok = true;
		float pathHalf = (spec.vehicleWidth * 2.f + spec.pedestrianWidth * 2.f) / 2.f;

		auto reproject = [&]() {
			auto [ax1, ay1] = ToLocal(*working, rotation, twx1, twy1);
			auto [ax2, ay2] = ToLocal(*working, rotation, twx2, twy2);
			return make_tuple(min(ax1, ax2), max(ax1, ax2), min(ay1, ay2), max(ay1, ay2));
		};

		auto cutKeepLower = [&](bool alongXAxis, float cutCoord) -> bool {
			auto res = working->SplitWithPath(alongXAxis, cutCoord, spec);
			if (!res.pathRoad) return false;
			pathRoadLinks.push_back({ res.pathRoad, res.endRoad1, res.endT1, res.endRoad2, res.endT2 });
			if (res.upperLot->GetSizeX() >= MIN_LOT_EXTENT && res.upperLot->GetSizeY() >= MIN_LOT_EXTENT && HasAnyBoundaryRoad(res.upperLot)) {
				survivors.push_back(res.upperLot);
			}
			else {
				delete res.upperLot;
			}
			delete working;
			working = res.lowerLot;
			return true;
		};
		auto cutKeepUpper = [&](bool alongXAxis, float cutCoord) -> bool {
			auto res = working->SplitWithPath(alongXAxis, cutCoord, spec);
			if (!res.pathRoad) return false;
			pathRoadLinks.push_back({ res.pathRoad, res.endRoad1, res.endT1, res.endRoad2, res.endT2 });
			if (res.lowerLot->GetSizeX() >= MIN_LOT_EXTENT && res.lowerLot->GetSizeY() >= MIN_LOT_EXTENT && HasAnyBoundaryRoad(res.lowerLot)) {
				survivors.push_back(res.lowerLot);
			}
			else {
				delete res.lowerLot;
			}
			delete working;
			working = res.upperLot;
			return true;
		};

		// 不带小路的普通切分：keepLower=true保留cutCoord较小的一侧作为目标，较大的一侧作为存活子块(有边界Road才留)；
		// keepLower=false相反。discardRest=true时剩下的那块直接丢弃。切分失败(边长不够)时什么都不动。
		auto plainSplit = [&](bool alongXAxis, float cutCoord, bool keepLower, bool discardRest) -> bool {
			auto res = working->SplitPlain(alongXAxis, cutCoord);
			if (!res.lowerLot) return false;
			Lot* keep = keepLower ? res.lowerLot : res.upperLot;
			Lot* rest = keepLower ? res.upperLot : res.lowerLot;
			if (!discardRest && rest->GetSizeX() >= MIN_LOT_EXTENT && rest->GetSizeY() >= MIN_LOT_EXTENT && HasAnyBoundaryRoad(rest)) {
				survivors.push_back(rest);
			}
			else {
				delete rest;
			}
			delete working;
			working = keep;
			return true;
		};

		bool depthAlongX = (direction == FACE_WEST || direction == FACE_EAST);
		bool touchesLowEnd = (direction == FACE_WEST || direction == FACE_NORTH);

		// 固定顺序：先沿道路方向(frontage轴)裁掉marginStart端、marginEnd端的多余部分，最后裁深度方向远离
		// 道路的一侧。沿路的切割线两端落在请求方向那条路和它对面的边上，请求方向必有路，所以一定能连通；
		// 沿路切过之后新小路成了深度切割线的端点路，深度这一刀也能连通。target贴着自由地的角/边的那一侧
		// 本来就不用切，所以居中是两刀沿路、贴角只有一刀。
		// 每一侧切完要给剩下的地留出一条小路加一块不小于MIN_LOT_EXTENT的地：该侧的空隙(目标边到自由地边
		// 的距离)不到 小路宽度+MIN_LOT_EXTENT 就不切，目标直接拉伸到那条边，所以实际占地可能比请求的大。
		const float minGap = pathHalf * 2.f + MIN_LOT_EXTENT;
		{
			auto [wxmin, wxmax, wymin, wymax] = reproject();
			float frontMin = depthAlongX ? wymin : wxmin;
			if (frontMin >= minGap) ok = cutKeepUpper(!depthAlongX, frontMin - pathHalf);
		}
		if (ok) {
			auto [wxmin, wxmax, wymin, wymax] = reproject();
			float frontMax = depthAlongX ? wymax : wxmax;
			float frontExtent = depthAlongX ? working->GetSizeY() : working->GetSizeX();
			if (frontExtent - frontMax >= minGap) ok = cutKeepLower(!depthAlongX, frontMax + pathHalf);
		}
		if (ok) {
			auto [wxmin, wxmax, wymin, wymax] = reproject();
			float depthMin = depthAlongX ? wxmin : wymin;
			float depthMax = depthAlongX ? wxmax : wymax;
			float depthExtent = depthAlongX ? working->GetSizeX() : working->GetSizeY();
			// 背后(远离请求方向的那一侧)本来就接着对侧的路时(比如放射臂)，目标和剩余的那块各有各的路，不需要
			// 再加一条深度小路，直接普通一分为二；背后没路才用小路给剩余地连路，小路也连不通(两个端点边都
			// 没路，被SplitWithPath拒绝)就按请求的深度普通一分为二、剩下的地块丢弃——都不算请求失败：
			// 园区只要请求方向有路就能通达。
			const bool farRoad = working->GetBoundaryRoad(direction ^ 1) != nullptr;
			if (touchesLowEnd) {
				if (depthExtent - depthMax >= minGap) {
					if (farRoad) plainSplit(depthAlongX, depthMax, true, false);
					else if (!cutKeepLower(depthAlongX, depthMax + pathHalf)) plainSplit(depthAlongX, depthMax, true, true);
				}
			}
			else {
				if (depthMin >= minGap) {
					if (farRoad) plainSplit(depthAlongX, depthMin, false, false);
					else if (!cutKeepUpper(depthAlongX, depthMin - pathHalf)) plainSplit(depthAlongX, depthMin, false, true);
				}
			}
		}

		if (!ok) {
			// working是最后一次失败的裁剪之前的状态(仍然有效，没有被delete)，survivors是
			// 期间已经成功剥离出去的存活子块——如果candidate本身已经被中途的裁剪delete掉
			// (working != candidate)，pool[i]这个槽位就是悬空指针，必须换成working，不能
			// 直接留着candidate的旧值。
			pool[i] = working;
			for (Lot* s : survivors) pool.push_back(s);
			return false;
		}

		outPlaced->SetPosition(working->GetPosX(), working->GetPosY(), working->GetSizeX(), working->GetSizeY());
		if (outBoundaryRoads) *outBoundaryRoads = working->GetBoundaryRoads();

		pool.erase(pool.begin() + i);
		delete working;
		for (Lot* s : survivors) {
			pool.push_back(s);
		}
		return true;
	}

	return false;
}

bool Lot::FindAdaptivePlacement(int direction, float minFrontage, float minDepth,
	const Lot*& outLot, float& outMarginStart, float& outMarginEnd, float& outDepth) const {
	bool depthAlongX = (direction == FACE_WEST || direction == FACE_EAST);

	// 纯查询:只用PeekFreeLots()。未初始化时拿this自己当唯一候选(不触发lazy-init分配)。
	// 命中的子块不要求贴着this最外层的原始边,贴着内部小路同样有效。
	vector<const Lot*> candidates = PeekFreeLots();
	if (candidates.empty()) {
		candidates.push_back(this);
	}

	const Lot* best = nullptr;
	float bestArea = -1.f;
	for (const Lot* candidate : candidates) {
		if (!candidate || !candidate->GetBoundaryRoad(direction)) continue;

		float frontageSize = depthAlongX ? candidate->GetSizeY() : candidate->GetSizeX();
		float depthSize = depthAlongX ? candidate->GetSizeX() : candidate->GetSizeY();
		if (frontageSize < minFrontage || depthSize < minDepth) continue;

		float area = frontageSize * depthSize;
		if (area > bestArea) {
			bestArea = area;
			best = candidate;
		}
	}
	if (!best) {
		return false;
	}

	// margin/depth相对best自己的尺寸反推(不是this的),调用方对best调RequestPlacement;
	// 换算到this坐标系再反推会在子块贴内部小路时找不到匹配。
	float frontageSize = depthAlongX ? best->GetSizeY() : best->GetSizeX();
	// RequestPlacement每裁一刀都要求剩下的至少MIN_LOT_EXTENT加一条小路宽,否则整次放置失败并把best搅成半切状态;
	// 所以剩余空间小于kMinLeftover(=小路1+3)时不留细边,直接并进占地。
	constexpr float kMinLeftover = 4.f;
	float depthSize = depthAlongX ? best->GetSizeX() : best->GetSizeY();
	float frontageLeft = frontageSize - minFrontage;
	if (frontageLeft < kMinLeftover) frontageLeft = 0.f;
	outLot = best;
	// 贴这条临街边的一端(角)，不居中。哪一端随机：marginStart/marginEnd只是边两端的距离，
	// 方向本身只选哪条边，不决定起点。调用方仍可自己把余量全挪到一端固定到某个角。
	const bool atStart = GetRandom(2) == 0;
	outMarginStart = atStart ? 0.f : frontageLeft;
	outMarginEnd = atStart ? frontageLeft : 0.f;
	outDepth = (depthSize - minDepth < kMinLeftover) ? depthSize : minDepth;
	return true;
}

namespace {
	// FillRemainder三步(只在本文件内部用):采样填满 -> 二分合并成树 -> 递归安置,见geometry.md。
	struct FillMergeNode {
		float acreage = 0.f;
		string type; // 只有叶子有意义；FILL_EMPTY_TYPE表示这段面积主动空置，不生成FillResult
		FillMergeNode* left = nullptr;
		FillMergeNode* right = nullptr;
		bool IsLeaf() const { return !left && !right; }
	};

	const string FILL_EMPTY_TYPE = "__EMPTY__";

	void DeleteFillMergeTree(FillMergeNode* node) {
		if (!node) return;
		DeleteFillMergeTree(node->left);
		DeleteFillMergeTree(node->right);
		delete node;
	}

	// 按candidates权重CDF反复抽类型直到累计面积达到acreageBlock;只有"抽到但剩余空间放不下"才计入attempts
	// (上限MAX_ALLOCATION_ATTEMPTS=16)。放完一个元素后剩余面积小于所有候选的下限时:能对半分就把采样减成一半、另一半留给下一次，
	// 否则并进该元素(可略超上限)，避免留碎空地。凑不满时补FILL_EMPTY_TYPE叶子补齐面积账目。
	vector<pair<string, float>> SampleFillElements(float acreageBlock,
		const vector<pair<string, float>>& candidates,
		const function<float(const string&)>& randomAcreage,
		const function<pair<float, float>(const string&)>& acreageMinMax) {

		vector<pair<string, float>> elements;
		float totalWeight = 0.f;
		for (auto& [type, w] : candidates) totalWeight += w;
		if (totalWeight <= 0.f) return elements;

		// 所有候选类型里最小的下限:放完一个元素后剩余面积若小于它,谁也放不下,会白白空置,见下面的并入。
		float globalMinAcreage = acreageMinMax(candidates.front().first).first;
		for (auto& [type, w] : candidates) globalMinAcreage = min(globalMinAcreage, acreageMinMax(type).first);

		constexpr int MAX_SAMPLE_ATTEMPTS = 16;
		float acreageTmp = 0.f;
		int attempts = 0;
		while (acreageTmp < acreageBlock && attempts < MAX_SAMPLE_ATTEMPTS) {
			float r = GetRandom(10000) / 10000.f * totalWeight;
			string chosenType = candidates.back().first;
			float acc = 0.f;
			for (auto& [type, w] : candidates) {
				acc += w;
				if (r <= acc) { chosenType = type; break; }
			}

			float acreage = randomAcreage(chosenType);
			float minA = acreageMinMax(chosenType).first;
			if (acreageBlock - acreageTmp < minA) {
				attempts++;
				continue;
			}
			if (acreageBlock - acreageTmp < acreage) {
				acreage = acreageBlock - acreageTmp;
			}
			// 放完后剩下的面积比任何类型的下限都小(谁也放不下,会留一块空地):
			// 能对半分且每半都不小于这个类型的下限,就把采样减小成剩余面积的一半,另一半留给下一次采样;
			// 否则(剩余面积不够分成两个)整块并进这个元素,可略超过它的上限。
			float remaining = acreageBlock - acreageTmp;
			float leftover = remaining - acreage;
			if (leftover > 1e-3f && leftover < globalMinAcreage) {
				acreage = (remaining * 0.5f >= minA) ? remaining * 0.5f : remaining;
			}
			elements.emplace_back(chosenType, acreage);
			acreageTmp += acreage;
		}

		if (acreageBlock - acreageTmp > 1e-3f) {
			elements.emplace_back(FILL_EMPTY_TYPE, acreageBlock - acreageTmp);
		}
		return elements;
	}

	// 按面积降序,反复合并末尾最小的两个元素成内部节点(面积相加),直到剩1或2个顶层节点。
	FillMergeNode* BuildFillMergeTree(vector<pair<string, float>>& elements) {
		vector<FillMergeNode*> nodes;
		nodes.reserve(elements.size());
		for (auto& [type, acreage] : elements) {
			FillMergeNode* leaf = new FillMergeNode();
			leaf->acreage = acreage;
			leaf->type = type;
			nodes.push_back(leaf);
		}
		sort(nodes.begin(), nodes.end(), [](FillMergeNode* a, FillMergeNode* b) {
			return a->acreage > b->acreage;
			});

		while (nodes.size() > 2) {
			FillMergeNode* merged = new FillMergeNode();
			merged->left = nodes[nodes.size() - 1];
			merged->right = nodes[nodes.size() - 2];
			merged->acreage = merged->left->acreage + merged->right->acreage;
			nodes.pop_back();

			int i = static_cast<int>(nodes.size()) - 2;
			for (; i >= 0; i--) {
				if (merged->acreage > nodes[i]->acreage) {
					nodes[i + 1] = nodes[i];
				}
				else {
					nodes[i + 1] = merged;
					break;
				}
			}
			if (i < 0) nodes[0] = merged;
		}

		if (nodes.empty()) return nullptr;
		if (nodes.size() == 1) return nodes[0];

		FillMergeNode* root = new FillMergeNode();
		root->left = nodes[0];
		root->right = nodes[1];
		root->acreage = root->left->acreage + root->right->acreage;
		return root;
	}

	// 把region按左右子树面积比例递归二分,每刀是真实的SplitWithPath(可能失败)。优先按较长边选轴,
	// 切不动换另一轴;两轴都不行就把region整个让给面积更大的子树(另一支作废,不产生FillResult)。
	void PlaceFillMergeNode(Lot* region, FillMergeNode* node, const PathLaneSpec& spec,
		vector<Lot::FillResult>& results, vector<PathRoadLink>& outLinks) {

		if (node->IsLeaf()) {
			if (node->type != FILL_EMPTY_TYPE) {
				results.push_back({ node->type, Quad(region->GetPosX(), region->GetPosY(),
					region->GetSizeX(), region->GetSizeY()), region->GetBoundaryRoads() });
			}
			delete region;
			delete node;
			return;
		}

		bool preferAlongX = region->GetSizeX() > region->GetSizeY();
		bool aIsLower = GetRandom(2) != 0;
		FillMergeNode* lowerChild = aIsLower ? node->left : node->right;
		FillMergeNode* upperChild = aIsLower ? node->right : node->left;
		float lowerRatio = lowerChild->acreage / node->acreage;

		auto tryAxis = [&](bool alongX) -> Lot::SplitResult {
			float depthExtent = alongX ? region->GetSizeX() : region->GetSizeY();
			return region->SplitWithPath(alongX, depthExtent * lowerRatio, spec);
			};

		Lot::SplitResult res = tryAxis(preferAlongX);
		if (!res.pathRoad) res = tryAxis(!preferAlongX);

		if (!res.pathRoad) {
			FillMergeNode* survivor = (node->left->acreage >= node->right->acreage) ? node->left : node->right;
			FillMergeNode* dropped = (survivor == node->left) ? node->right : node->left;
			DeleteFillMergeTree(dropped);
			delete node;
			PlaceFillMergeNode(region, survivor, spec, results, outLinks);
			return;
		}

		outLinks.push_back({ res.pathRoad, res.endRoad1, res.endT1, res.endRoad2, res.endT2 });
		delete region;
		delete node;
		PlaceFillMergeNode(res.lowerLot, lowerChild, spec, results, outLinks);
		PlaceFillMergeNode(res.upperLot, upperChild, spec, results, outLinks);
	}
}

vector<Lot::FillResult> Lot::FillRemainder(const PathLaneSpec& spec,
	const function<float(const string&)>& randomAcreage,
	const function<pair<float, float>(const string&)>& acreageMinMax) {

	vector<FillResult> results;
	if (candidates.empty()) return results;

	auto& pool = GetFreeLots();

	// 每个满足MIN_LOT_EXTENT的freeLots条目当成一个独立容器，各自跑一遍"采样填满->合并->
	// 递归二分"，互不共享采样进度(对应"通过权重填满所有子lot")；不满足MIN_LOT_EXTENT的条目
	// (某边小于3=30m)保留在pool原地不动、不填建筑。
	vector<Lot*> toProcess;
	for (size_t i = 0; i < pool.size(); ) {
		if (pool[i]->GetSizeX() >= MIN_LOT_EXTENT && pool[i]->GetSizeY() >= MIN_LOT_EXTENT) {
			toProcess.push_back(pool[i]);
			pool.erase(pool.begin() + i);
		}
		else {
			i++;
		}
	}

	vector<PathRoadLink> newLinks;
	for (Lot* target : toProcess) {
		vector<pair<string, float>> elements = SampleFillElements(target->GetAcreage(), candidates, randomAcreage, acreageMinMax);
		if (elements.empty()) {
			delete target;
			continue;
		}
		FillMergeNode* root = BuildFillMergeTree(elements);
		PlaceFillMergeNode(target, root, spec, results, newLinks);
	}

	pathRoadLinks.insert(pathRoadLinks.end(), newLinks.begin(), newLinks.end());
	return results;
}

const vector<PathRoadLink>& Lot::GetPathRoadLinks() const {
	return pathRoadLinks;
}

vector<PathRoadLink> Lot::TakePathRoadLinks() {
	vector<PathRoadLink> result = std::move(pathRoadLinks);
	pathRoadLinks.clear();
	return result;
}

void Lot::AdoptPathRoadLinks(vector<PathRoadLink>&& links) {
	for (PathRoadLink& link : links) {
		pathRoadLinks.push_back(std::move(link));
	}
}

vector<Road*> Lot::GetPathRoads() const {
	vector<Road*> result;
	result.reserve(pathRoadLinks.size());
	for (const PathRoadLink& link : pathRoadLinks) {
		result.push_back(link.road);
	}
	return result;
}

void Lot::AddCandidate(const string& type, float weight) {
	candidates.emplace_back(type, weight);
}

const vector<pair<string, float>>& Lot::GetCandidates() const {
	return candidates;
}

void Lot::ClearCandidates() {
	candidates.clear();
}

// 贴合请求折线的采样间距(地图element单位)：路/轨道是平滑曲线，0.5对地形贴合(格点间距1/16)足够。
#define TERRAIN_FIT_SAMPLE_SPACING 0.5f

// 平面上弯曲的连接按约这么长(地图单位)一段切成直弦，每段一个挖洞矩形，洞沿着曲线走。
#define HATCH_CURVE_CHORD 1.f
// 平面上偏离首尾直线超过这个距离(地图单位)才算弯曲；直的(包括只有高度起伏的扁S)整段一个矩形。
#define HATCH_CURVE_TOLERANCE 0.02f

void BuildHatch(const Connection* connection, float t1, float t2, float width, bool tunnel, vector<TerrainHatch>& out,
	float startWallBottom, float endWallBottom) {
	if (!connection) return;

	float total = connection->CalcDistance(t1, t2);
	if (total <= 0.f) return;

	// 弯不弯：中间几个采样点到首尾连线的平面距离。
	int pieces = 1;
	{
		Node a = connection->GetPoint(t1), b = connection->GetPoint(t2);
		float cx = b.GetX() - a.GetX(), cy = b.GetY() - a.GetY(), cl = sqrtf(cx * cx + cy * cy);
		float deviation = 0.f;
		for (int k = 1; k < 8; k++) {
			Node p = connection->GetPoint(t1 + (t2 - t1) * static_cast<float>(k) / 8.f);
			float px = p.GetX() - a.GetX(), py = p.GetY() - a.GetY();
			float d = cl > 1e-6f ? fabsf(px * cy - py * cx) / cl : sqrtf(px * px + py * py);
			deviation = max(deviation, d);
		}
		if (deviation > HATCH_CURVE_TOLERANCE) pieces = max(1, static_cast<int>(ceilf(total / HATCH_CURVE_CHORD)));
	}

	for (int i = 0; i < pieces; i++) {
		float ta = t1 + (t2 - t1) * static_cast<float>(i) / static_cast<float>(pieces);
		float tb = t1 + (t2 - t1) * static_cast<float>(i + 1) / static_cast<float>(pieces);
		Node p1 = connection->GetPoint(ta);
		Node p2 = connection->GetPoint(tb);

		float dx = p2.GetX() - p1.GetX();
		float dy = p2.GetY() - p1.GetY();
		float length = pieces == 1 ? total : connection->CalcDistance(ta, tb);
		if (length <= 0.f) continue;

		float rotation = atan2(dy, dx);
		float cx = (p1.GetX() + p2.GetX()) * 0.5f;
		float cy = (p1.GetY() + p2.GetY()) * 0.5f;

		TerrainHatch hatch;
		hatch.quad = Quad(cx, cy, length, width);
		hatch.rotation = rotation;
		if (tunnel) {
			hatch.wall = true;
			hatch.floorStart = p1.GetZ();
			hatch.floorEnd = p2.GetZ();
			// 端墙只在整段的首/尾：分段时中间的接缝不加。
			if (i == 0 && startWallBottom != kNoEndWall) { hatch.startWall = true; hatch.startWallBottom = startWallBottom; }
			if (i == pieces - 1 && endWallBottom != kNoEndWall) { hatch.endWall = true; hatch.endWallBottom = endWallBottom; }
		}
		out.push_back(hatch);
	}
}

void BuildTerrainFit(const Connection* connection, float t1, float t2, float width, float falloff, vector<TerrainFitRequest>& out) {
	if (!connection) return;

	float length = connection->CalcDistance(t1, t2);
	if (length <= 0.f || width <= 0.f) return;

	TerrainFitRequest request;
	request.width = width;
	request.falloff = max(falloff, 0.f);
	int segments = max(1, static_cast<int>(ceil(length / TERRAIN_FIT_SAMPLE_SPACING)));
	for (int i = 0; i <= segments; i++) {
		float t = t1 + (t2 - t1) * static_cast<float>(i) / static_cast<float>(segments);
		Node p = connection->GetPoint(t);
		request.centerline.push_back({ p.GetX(), p.GetY(), p.GetZ() });
	}
	out.push_back(std::move(request));
}
