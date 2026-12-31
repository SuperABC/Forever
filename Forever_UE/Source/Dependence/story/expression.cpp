#include "expression.h"

#include "event.h"

#include <iostream>
#include <vector>
#include <sstream>
#include <memory>
#include <cmath>
#include <stack>
#include <algorithm>
#include <cctype>
#include <locale>
#include <cstring>
#include <limits>


using namespace std;

ExpressionNode::ExpressionNode() {

}

ExpressionNode::~ExpressionNode() {

}

VariableExpression::VariableExpression(const string& expression) :
	name(expression) {

}

VariableExpression::~VariableExpression() {

}

VARIABLE_SCOPE ResolveVariableName(const string& name, string& outKey) {
	static const pair<const char*, VARIABLE_SCOPE> prefixes[] = {
		{ "self", VARIABLE_SCOPE_SELF }, { "system", VARIABLE_SCOPE_SYSTEM }, { "local", VARIABLE_SCOPE_LOCAL },
	};
	for (const auto& [prefix, scope] : prefixes) {
		size_t length = strlen(prefix);
		if (name.size() > length && name.compare(0, length, prefix) == 0 && name[length] == '.') {
			outKey = name.substr(length + 1);
			return scope;
		}
	}
	// 没有(认识的)前缀：全局变量，整个名字就是变量名——"fuck_mona"不会被拆成前缀"fuck"。
	outKey = name;
	return VARIABLE_SCOPE_GLOBAL;
}

void FlattenJson(const string& name, const JsonValue& value, const function<void(const string&, const ValueType&)>& setter) {
	if (value.IsObject()) {
		for (const string& member : value.GetMembers()) {
			FlattenJson(name.empty() ? member : name + "." + member, value[member], setter);
		}
	}
	else if (value.IsArray()) {
		// 数组名本身的值是长度：展平之后数组名原本没有值，不会和任何字段撞名。
		if (!name.empty()) setter(name, ValueType(static_cast<int>(value.size())));
		for (unsigned int i = 0; i < value.size(); i++) {
			FlattenJson(name + "[" + to_string(i) + "]", value[i], setter);
		}
	}
	else if (name.empty()) {
		return;
	}
	else if (value.IsBool()) {
		setter(name, ValueType(value.AsBool()));
	}
	else if (value.GetType() == DATA_INT || value.GetType() == DATA_UINT || value.GetType() == DATA_DOUBLE) {
		// 脚本的整数是32位，放不下的(比如以分为单位的大额资金)换成double。按存储类型判断，不能只靠IsIntegral/IsDouble：
		// 超出32位的整数两个都返回false，那样整个字段会被漏掉。
		if (value.IsInt()) setter(name, ValueType(value.AsInt()));
		else setter(name, ValueType(value.AsDouble()));
	}
	else if (value.IsString()) {
		setter(name, ValueType(value.AsString()));
	}
}

// 变量名里的内嵌表达式：名字的任意一段可以写成$$(表达式)，先求值、转成字符串(整数不带小数)再替换回名字，
// 例如delivery[$$($$self.i)].address。括号按配平找(可嵌套、跳过引号里的括号)。
static size_t FindMatchingParen(const string& text, size_t open) {
	int depth = 0;
	for (size_t i = open; i < text.length(); i++) {
		char c = text[i];
		if (c == '"' || c == '\'') {
			size_t end = i + 1;
			while (end < text.length() && text[end] != c) {
				if (text[end] == '\\') end++;
				end++;
			}
			i = end;
			continue;
		}
		if (c == '(') depth++;
		else if (c == ')') {
			depth--;
			if (depth == 0) return i;
		}
	}
	return string::npos;
}

string ExpandVariableName(const string& name, const ScriptContext& context) {
	if (name.find("$$(") == string::npos) return name;
	string result;
	size_t i = 0;
	while (i < name.length()) {
		if (name.compare(i, 3, "$$(") == 0) {
			size_t close = FindMatchingParen(name, i + 2);
			if (close == string::npos) break;
			result += ToString(EvaluateExpression(name.substr(i + 3, close - i - 3), context));
			i = close + 1;
		}
		else {
			result += name[i++];
		}
	}
	return result;
}

ValueType VariableExpression::Evaluate(const ScriptContext& context) const {
	// 前缀规则见ResolveVariableName：self./system./local.路由到对应变量池，没有前缀的是全局变量。
	// 变量不存在时返回0。
	string key;
	const string resolvedName = ExpandVariableName(name, context); // 名字里的$$(表达式)先展开
	switch (ResolveVariableName(resolvedName, key)) {
	case VARIABLE_SCOPE_SELF:
		if (context.self) {
			if (const ValueType* value = context.self->FindValue(key)) return *value;
		}
		break;
	case VARIABLE_SCOPE_SYSTEM:
		if (context.system) {
			if (const ValueType* value = context.system->FindValue(key)) return *value;
		}
		break;
	case VARIABLE_SCOPE_LOCAL:
		if (context.localScope) {
			ValueType value;
			if (context.localScope->Find(key, value)) return value;
		}
		if (context.local) {
			// 事件把值交给这个回调，在这里(调用方这一侧)拷一份带走。
			ValueType value;
			if (context.local->GetLocalValue(key, [&value](const ValueType& found) { value = found; })) return value;
		}
		break;
	case VARIABLE_SCOPE_GLOBAL:
		if (context.global) {
			if (const ValueType* value = context.global->FindValue(key)) return *value;
		}
		break;
	}

	return 0;
}

ConstantExpression::ConstantExpression(ValueType expression) : value(expression) {

}

ConstantExpression::~ConstantExpression() {

}

ValueType ConstantExpression::Evaluate(const ScriptContext& context) const {
	return value;
}

ArrayExpression::ArrayExpression(vector<shared_ptr<ExpressionNode>> expression)
	: elements(move(expression)) {

}

ArrayExpression::~ArrayExpression() {

}

ValueType ArrayExpression::Evaluate(const ScriptContext& context) const {
	string result = "[";
	for (size_t i = 0; i < elements.size(); i++) {
		auto value = elements[i]->Evaluate(context);
		result += ToString(value);
		if (i < elements.size() - 1) {
			result += ", ";
		}
	}
	result += "]";
	return result;
}

vector<ValueType> ArrayExpression::GetElementValues(const ScriptContext& context) const {
	vector<ValueType> values;
	for (const auto& element : elements) {
		values.push_back(element->Evaluate(context));
	}
	return values;
}

namespace {
	// Unary/BinaryExpression/Condition共用的"值转布尔"规则：数值非0、字符串非空为真。
	bool ValueToBool(const ValueType& value) {
		return ToBool(value);
	}

	int CheckedInt(long long value, const char* operation) {
		if (value < numeric_limits<int>::min() || value > numeric_limits<int>::max()) {
			THROW_EXCEPTION(DataException, string("Integer overflow in ") + operation + ".\n");
		}
		return static_cast<int>(value);
	}

	// 字面量超出int：留到求值时抛DataException，不要被Expression::Parse的语法错误处理吞掉。
	class IntegerLiteralOverflowExpression : public ExpressionNode {
	public:
		explicit IntegerLiteralOverflowExpression(string text) : text(move(text)) {}
		ValueType Evaluate(const ScriptContext&) const override {
			THROW_EXCEPTION(DataException, "Integer literal out of range: " + text + ".\n");
		}
	private:
		string text;
	};

	// 一元负号在中缀转后缀时改写成的内部token(含控制字符，不可能和脚本里的token冲突)
	const string NEGATE_TOKEN = "\x01negate";
}

UnaryExpression::UnaryExpression(UnaryOperator op, shared_ptr<ExpressionNode> operand)
	: operand(op), expression(move(operand)) {

}

UnaryExpression::~UnaryExpression() {

}

ValueType UnaryExpression::Evaluate(const ScriptContext& context) const {
	auto value = expression->Evaluate(context);

	switch (operand) {
	case UnaryOperator::NEGATE:
		return ApplyNegate(value);
	case UnaryOperator::LOGICAL_NOT:
		return ApplyLogicalNot(value);
	default:
		THROW_EXCEPTION(DataException, "Unknown unary operator.\n");
	}
}

ValueType UnaryExpression::ApplyNegate(const ValueType& value) const {
	return visit([](const auto& v) -> ValueType {
		using T = decay_t<decltype(v)>;
		if constexpr (is_same_v<T, int>) {
			if (v == numeric_limits<int>::min()) {
				THROW_EXCEPTION(DataException, "Integer overflow in negation.\n");
			}
			return -v;
		}
		else if constexpr (is_same_v<T, double>) {
			return -v;
		}
		else {
			THROW_EXCEPTION(DataException, "Cannot apply negate to boolean or non-numeric type.\n");
		}
		}, value);
}

ValueType UnaryExpression::ApplyLogicalNot(const ValueType& value) const {
	bool v = ConvertToBool(value);
	return !v;
}

bool UnaryExpression::ConvertToBool(const ValueType& value) const {
	return ValueToBool(value);
}

BinaryExpression::BinaryExpression(shared_ptr<ExpressionNode> left,
	shared_ptr<ExpressionNode> right,
	BinaryOperator op)
	: left(move(left)), right(move(right)), operand(op) {
}

BinaryExpression::~BinaryExpression() {

}

ValueType BinaryExpression::Evaluate(const ScriptContext& context) const {
	if (operand == BinaryOperator::INCLUDE) {
		auto array_expr = dynamic_cast<ArrayExpression*>(right.get());
		if (!array_expr) {
			THROW_EXCEPTION(DataException, "Right operand of 'in' must be an array.\n");
		}

		auto array_values = array_expr->GetElementValues(context);
		bool found = false;

		auto left_val = left->Evaluate(context);
		for (const auto& array_val : array_values) {
			if (GetComparisonResult(left_val, array_val, BinaryOperator::EQUAL)) {
				found = true;
				break;
			}
		}

		return found;
	}

	if (operand == BinaryOperator::LOGICAL_AND) {
		bool left_val = ConvertToBool(left->Evaluate(context));
		if (!left_val) return false;
		bool right_val = ConvertToBool(right->Evaluate(context));
		return right_val;
	}

	if (operand == BinaryOperator::LOGICAL_OR) {
		bool left_val = ConvertToBool(left->Evaluate(context));
		if (left_val) return true;
		bool right_val = ConvertToBool(right->Evaluate(context));
		return right_val;
	}

	auto left_val = left->Evaluate(context);
	auto right_val = right->Evaluate(context);

	switch (operand) {
	case BinaryOperator::EQUAL:
	case BinaryOperator::NOT_EQUAL:
	case BinaryOperator::GREATER:
	case BinaryOperator::GREATER_EQUAL:
	case BinaryOperator::LESS:
	case BinaryOperator::LESS_EQUAL:
		return CompareValues(left_val, right_val, operand);

	case BinaryOperator::ADD:
	case BinaryOperator::SUBTRACT:
	case BinaryOperator::MULTIPLY:
	case BinaryOperator::DIVIDE:
	case BinaryOperator::MODULO:
	case BinaryOperator::EXPONENT:
		return ComputeArithmetic(left_val, right_val, operand);

	default:
		THROW_EXCEPTION(DataException, "Unknown binary operator.\n");
	}
}

bool BinaryExpression::GetComparisonResult(const ValueType& left, const ValueType& right, BinaryOperator op) const {
	ValueType result = CompareValues(left, right, op);
	if (auto bool_result = get_if<bool>(&result)) {
		return *bool_result;
	}
	THROW_EXCEPTION(DataException, "Comparison must return boolean value.\n");
}

ValueType BinaryExpression::CompareValues(const ValueType& left, const ValueType& right, BinaryOperator op) const {
	bool result = visit([op](const auto& l, const auto& r) -> bool {
		using T1 = decay_t<decltype(l)>;
		using T2 = decay_t<decltype(r)>;

		if constexpr (is_same_v<T1, T2>) {
			return CompareSameType(l, r, op);
		}
		else {
			return CompareDifferentType(l, r, op);
		}
		}, left, right);

	return result;
}

ValueType BinaryExpression::ComputeArithmetic(const ValueType& left, const ValueType& right, BinaryOperator op) const {
	if (op == BinaryOperator::ADD) {
		// 如果至少有一个操作数是字符串，进行字符串连接
		if (holds_alternative<string>(left) || holds_alternative<string>(right)) {
			return ToString(left) + ToString(right);
		}
	}

	return visit([op](const auto& l, const auto& r) -> ValueType {
		using T1 = decay_t<decltype(l)>;
		using T2 = decay_t<decltype(r)>;

		// 如果两个操作数都是整数，进行整数运算
		if constexpr (is_same_v<T1, int> && is_same_v<T2, int>) {
			switch (op) {
			case BinaryOperator::ADD: return CheckedInt(static_cast<long long>(l) + r, "addition");
			case BinaryOperator::SUBTRACT: return CheckedInt(static_cast<long long>(l) - r, "subtraction");
			case BinaryOperator::MULTIPLY: return CheckedInt(static_cast<long long>(l) * r, "multiplication");
			case BinaryOperator::DIVIDE:
				if (r == 0) {
					THROW_EXCEPTION(DataException, "Division by zero.\n");
				}
				if (l == numeric_limits<int>::min() && r == -1) {
					THROW_EXCEPTION(DataException, "Integer overflow in division.\n");
				}
				return l / r;
			case BinaryOperator::MODULO:
				if (r == 0) {
					THROW_EXCEPTION(DataException, "Modulo by zero.\n");
				}
				if (l == numeric_limits<int>::min() && r == -1) {
					THROW_EXCEPTION(DataException, "Integer overflow in modulo.\n");
				}
				return l % r;
			case BinaryOperator::EXPONENT: {
				if (r < 0) {
					double result = pow(static_cast<double>(l), static_cast<double>(r));
					return result;
				}
				long long result = 1;
				for (int i = 0; i < r; i++) {
					result *= l;
					if (result < numeric_limits<int>::min() || result > numeric_limits<int>::max()) {
						THROW_EXCEPTION(DataException, "Integer overflow in exponentiation.\n");
					}
				}
				return static_cast<int>(result);
			}
			default:
				THROW_EXCEPTION(DataException, "Unsupported arithmetic operator.\n");
			}
		}
		// 如果至少有一个操作数是浮点数，进行浮点数运算
		else if constexpr ((is_arithmetic_v<T1> && is_arithmetic_v<T2>) &&
			!(is_same_v<T1, bool> || is_same_v<T2, bool>)) {
			double l_val = static_cast<double>(l);
			double r_val = static_cast<double>(r);

			switch (op) {
			case BinaryOperator::ADD: return l_val + r_val;
			case BinaryOperator::SUBTRACT: return l_val - r_val;
			case BinaryOperator::MULTIPLY: return l_val * r_val;
			case BinaryOperator::DIVIDE:
				if (abs(r_val) < 1e-10) {
					THROW_EXCEPTION(DataException, "Division by zero.\n");
				}
				return l_val / r_val;
			case BinaryOperator::MODULO:
				if (abs(r_val) < 1e-10) {
					THROW_EXCEPTION(DataException, "Modulo by zero.\n");
				}
				return fmod(l_val, r_val);
			case BinaryOperator::EXPONENT:
				return pow(l_val, r_val);
			default:
				THROW_EXCEPTION(DataException, "Unsupported arithmetic operator.\n");
			}
		}
		else {
			THROW_EXCEPTION(DataException, "Arithmetic operations only supported for numeric types.\n");
		}
		}, left, right);
}

bool BinaryExpression::ConvertToBool(const ValueType& value) const {
	return ValueToBool(value);
}

bool Expression::Parse(const string& expr) {
	try {
		vector<string> tokens = Tokenize(expr);
		if (tokens.size() > 0) root = ParseExpression(tokens);
		else root = nullptr;
		return true;
	}
	catch (const exception& e) {
		debugf(DebugLevel::Warning, "Expression parse error: %s\n", e.what());
		root = nullptr;
		return false;
	}
}

bool Expression::EvaluateBool(const ScriptContext& context) const {
	if (!root) {
		return true;
	}

	return ValueToBool(root->Evaluate(context));
}

ValueType Expression::EvaluateValue(const ScriptContext& context) const {
	if (!root) {
		return string("");
	}
	return root->Evaluate(context);
}

ValueType EvaluateExpression(const string& source, const ScriptContext& context) {
	Expression expression;
	if (!expression.Parse(source)) {
		debugf(DebugLevel::Warning, "EvaluateExpression: parse failed, treated as empty: %s\n", source.c_str());
	}
	return expression.EvaluateValue(context);
}

bool EvaluateExpressionBool(const string& source, const ScriptContext& context) {
	Expression expression;
	// 解析失败的条件按false处理(而不是被当成空表达式=恒成立)
	if (!expression.Parse(source)) {
		debugf(DebugLevel::Warning, "EvaluateExpressionBool: parse failed, treated as false: %s\n", source.c_str());
		return false;
	}
	return expression.EvaluateBool(context);
}

static size_t FindMatchingQuote(const string& expr, size_t start) {
	char quote = expr[start];
	if (quote != '"' && quote != '\'')
		return string::npos;
	for (size_t i = start + 1; i < expr.length(); i++) {
		if (expr[i] == '\\') {
			i++;
			continue;
		}
		if (expr[i] == quote)
			return i;
	}
	return string::npos;
}

// expr[start]是'['，后面紧跟若干数字和']'
static bool IsIndexSuffix(const string& expr, size_t start) {
	size_t i = start + 1;
	size_t digits = 0;
	while (i < expr.length() && isdigit(static_cast<unsigned char>(expr[i]))) {
		i++;
		digits++;
	}
	return digits > 0 && i < expr.length() && expr[i] == ']';
}

vector<string> Expression::Tokenize(const string& expr) {
	vector<string> tokens;
	string current;
	size_t i = 0;
	while (i < expr.length()) {
		char c = expr[i];

		if (IsSpaceChar(c)) {
			if (!current.empty()) {
				tokens.push_back(current);
				current.clear();
			}
			++i;
		}
		else if (c == '"' || c == '\'') {
			if (!current.empty()) {
				tokens.push_back(current);
				current.clear();
			}
			size_t end = FindMatchingQuote(expr, i);
			if (end == string::npos) {
				THROW_EXCEPTION(DataException, "Unmatched quote in expression");
			}
			string quoted = expr.substr(i, end - i + 1);
			tokens.push_back(quoted);
			i = end + 1;
		}
		else if (c == '$' && expr.compare(i, 3, "$$(") == 0 && (current.empty() || current.compare(0, 2, "$$") == 0)) {
			// 变量名里的内嵌表达式$$(...)：整段(含括号)并进当前变量token，求值时由ExpandNameExpressions展开
			size_t close = FindMatchingParen(expr, i + 2);
			if (close == string::npos) {
				THROW_EXCEPTION(DataException, "Unmatched parenthesis in variable name expression");
			}
			current += expr.substr(i, close - i + 1);
			i = close + 1;
		}
		else if (c == '[' && current.size() > 2 && current.compare(0, 2, "$$") == 0 && expr.compare(i + 1, 3, "$$(") == 0) {
			// 数组项下标由内嵌表达式给出：[$$(表达式)]，同样整段并进变量token
			size_t close = FindMatchingParen(expr, i + 3);
			if (close == string::npos || close + 1 >= expr.length() || expr[close + 1] != ']') {
				THROW_EXCEPTION(DataException, "Malformed [$$(expr)] index in variable name");
			}
			current += expr.substr(i, close + 2 - i);
			i = close + 2;
		}
		else if (c == '[' && current.size() > 2 && current.compare(0, 2, "$$") == 0 && IsIndexSuffix(expr, i)) {
			// 紧跟在变量名后的[数字]是展平出来的数组项名字(如$$local.items[0].x)，并进变量token，
			// 不当数组字面量
			size_t close = expr.find(']', i);
			current += expr.substr(i, close - i + 1);
			i = close + 1;
		}
		else if (IsOperatorChar(c) || c == '(' || c == ')' || c == '[' || c == ']' || c == ',') {
			if (!current.empty()) {
				tokens.push_back(current);
				current.clear();
			}
			if ((c == '&' && i + 1 < expr.length() && expr[i + 1] == '&') ||
				(c == '|' && i + 1 < expr.length() && expr[i + 1] == '|') ||
				(c == '=' && i + 1 < expr.length() && expr[i + 1] == '=') ||
				(c == '!' && i + 1 < expr.length() && expr[i + 1] == '=') ||
				(c == '<' && i + 1 < expr.length() && expr[i + 1] == '=') ||
				(c == '>' && i + 1 < expr.length() && expr[i + 1] == '=')) {
				tokens.push_back(string(1, c) + string(1, expr[i + 1]));
				i += 2;
			}
			else {
				tokens.push_back(string(1, c));
				++i;
			}
		}
		else {
			if (c == '$' && !current.empty() && current.back() != '$') {
				tokens.push_back(current);
				current.clear();
			}
			current += c;
			++i;
		}
	}

	if (!current.empty()) {
		tokens.push_back(current);
	}
	return tokens;
}

bool Expression::OperatorChar(char c) {
	return IsOperatorChar(c);
}

shared_ptr<ExpressionNode> Expression::ParseExpression(const vector<string>& tokens) {
	vector<string> postfix = InfixToPostfix(tokens);
	return ParsePostfix(postfix);
}

vector<string> Expression::InfixToPostfix(const vector<string>& infix) {
	vector<string> postfix;
	stack<string> opStack;
	string prev;

	// "-"出现在表达式开头、运算符、左括号/左方括号/逗号之后时是一元负号
	auto isUnaryContext = [&](const string& t) {
		return t.empty() || IsOperator(t) || t == "(" || t == "[" || t == ",";
	};

	// 前一个 token 是右值（operand、)、]），即可作为隐式 + 的左侧
	auto isRhs = [&](const string& t) {
		return !t.empty() && !IsOperator(t) && t != "(" && t != "[" && t != ",";
	};

	for (const auto& token : infix) {
		bool isOperand = !IsOperator(token) && token != "(" && token != ")"
			&& token != "[" && token != "]" && token != ",";

		// 相邻 operand 之间插入隐式 + 实现字符串模板拼接
		if (isOperand && isRhs(prev)) {
			while (!opStack.empty() && opStack.top() != "(" &&
				HigherPrecedence(opStack.top(), "+")) {
				postfix.push_back(opStack.top());
				opStack.pop();
			}
			opStack.push("+");
		}

		if (token == "-" && isUnaryContext(prev)) {
			// 前缀运算符不弹栈，直接入栈
			opStack.push(NEGATE_TOKEN);
		}
		else if (IsOperator(token)) {
			while (!opStack.empty() && opStack.top() != "(" &&
				HigherPrecedence(opStack.top(), token)) {
				postfix.push_back(opStack.top());
				opStack.pop();
			}
			opStack.push(token);
		}
		else if (token == "(") {
			opStack.push(token);
		}
		else if (token == ")") {
			while (!opStack.empty() && opStack.top() != "(") {
				if (opStack.top() == "[") {
					THROW_EXCEPTION(DataException, "Mismatched parentheses or brackets.\n");
				}
				postfix.push_back(opStack.top());
				opStack.pop();
			}
			if (opStack.empty()) {
				THROW_EXCEPTION(DataException, "Mismatched parentheses.\n");
			}
			opStack.pop();
		}
		else if (token == "[") {
			postfix.push_back(token);
			opStack.push(token);
		}
		else if (token == ",") {
			while (!opStack.empty() && opStack.top() != "(" && opStack.top() != "[") {
				postfix.push_back(opStack.top());
				opStack.pop();
			}
			if (opStack.empty() || opStack.top() != "[") {
				THROW_EXCEPTION(DataException, "Comma outside array or inside parentheses.\n");
			}
			postfix.push_back(token);
		}
		else if (token == "]") {
			while (!opStack.empty() && opStack.top() != "(" && opStack.top() != "[") {
				postfix.push_back(opStack.top());
				opStack.pop();
			}
			if (opStack.empty() || opStack.top() != "[") {
				THROW_EXCEPTION(DataException, "Mismatched brackets.\n");
			}
			opStack.pop();
			postfix.push_back(token);
		}
		else {
			postfix.push_back(token);
		}

		prev = token;
	}

	while (!opStack.empty()) {
		if (opStack.top() == "(" || opStack.top() == "[") {
			THROW_EXCEPTION(DataException, "Mismatched parentheses or brackets.\n");
		}
		postfix.push_back(opStack.top());
		opStack.pop();
	}

	return postfix;
}

shared_ptr<ExpressionNode> Expression::ParsePostfix(const vector<string>& postfix) {
	struct ArrayFrame {
		size_t base = 0; // 数组开始前表达式栈的大小：数组里的运算只能取这个之上的值
		vector<shared_ptr<ExpressionNode>> elements;
	};
	stack<shared_ptr<ExpressionNode>> exprStack;
	vector<ArrayFrame> arrayFrames;

	for (size_t i = 0; i < postfix.size(); i++) {
		const auto& token = postfix[i];
		const size_t base = arrayFrames.empty() ? 0 : arrayFrames.back().base;

		if (token == "[") {
			if (!arrayFrames.empty()) {
				THROW_EXCEPTION(DataException, "Nested arrays are not supported.\n");
			}
			arrayFrames.push_back(ArrayFrame{ exprStack.size(), {} });
		}
		else if (token == ",") {
			if (arrayFrames.empty()) {
				THROW_EXCEPTION(DataException, "Comma outside array.\n");
			}
			ArrayFrame& frame = arrayFrames.back();
			if (exprStack.size() != frame.base + 1) {
				THROW_EXCEPTION(DataException, "Expected one expression before comma in array.\n");
			}
			frame.elements.push_back(move(exprStack.top()));
			exprStack.pop();
		}
		else if (token == "]") {
			if (arrayFrames.empty()) {
				THROW_EXCEPTION(DataException, "Mismatched array bracket.\n");
			}
			ArrayFrame frame = move(arrayFrames.back());
			arrayFrames.pop_back();
			if (exprStack.size() == frame.base + 1) {
				frame.elements.push_back(move(exprStack.top()));
				exprStack.pop();
			}
			else if (exprStack.size() != frame.base) {
				THROW_EXCEPTION(DataException, "Invalid expression in array.\n");
			}
			exprStack.push(make_unique<ArrayExpression>(move(frame.elements)));
		}
		else if (IsOperator(token)) {
			if (token == NEGATE_TOKEN) {
				if (exprStack.size() < base + 1) {
					THROW_EXCEPTION(DataException, "Insufficient operands for unary minus.\n");
				}
				auto operand = move(exprStack.top());
				exprStack.pop();
				exprStack.push(make_unique<UnaryExpression>(UnaryOperator::NEGATE, move(operand)));
			}
			else if (token == "!" && exprStack.size() >= base + 1) {
				auto operand = move(exprStack.top());
				exprStack.pop();
				exprStack.push(make_unique<UnaryExpression>(UnaryOperator::LOGICAL_NOT, move(operand)));
			}
			else if (exprStack.size() < base + 2) {
				THROW_EXCEPTION(DataException, "Insufficient operands for operator: " + token + ".\n");
			}
			else {
				auto right = move(exprStack.top());
				exprStack.pop();
				auto left = move(exprStack.top());
				exprStack.pop();

				BinaryOperator op = GetOperator(token);
				exprStack.push(make_unique<BinaryExpression>(move(left), move(right), op));
			}
		}
		else {
			exprStack.push(ParseOperand(token));
		}
	}

	if (exprStack.size() != 1) {
		THROW_EXCEPTION(DataException, "Invalid expression.\n");
	}

	return move(exprStack.top());
}

bool Expression::IsOperator(const string& token) {
	return token == NEGATE_TOKEN || token == "+" || token == "-" || token == "*" || token == "/" ||
		token == "%" || token == "^" || token == "==" || token == "!=" ||
		token == ">" || token == ">=" || token == "<" || token == "<=" ||
		token == "in" || token == "&&" || token == "||" || token == "!";
}

bool Expression::HigherPrecedence(const string& op1, const string& op2) {
	int prec1 = GetPrecedence(op1);
	int prec2 = GetPrecedence(op2);

	if (prec1 == prec2) {
		return !RightAssociative(op1);
	}
	return prec1 > prec2;
}

int Expression::GetPrecedence(const string& op) const {
	if (op == "!") return 8;
	if (op == "^") return 7;
	// 一元负号比^低、不比*高：-2^2 == -(2^2)
	if (op == "*" || op == NEGATE_TOKEN || op == "/" || op == "%") return 6;
	if (op == "+" || op == "-") return 5;
	if (op == "in") return 4;
	if (op == "==" || op == "!=" || op == ">" || op == ">=" || op == "<" || op == "<=") return 4;
	if (op == "&&") return 3;
	if (op == "||") return 2;
	return 0;
}

bool Expression::RightAssociative(const string& op) {
	return op == "^" || op == "!";
}

BinaryOperator Expression::GetOperator(const string& token) const {
	if (token == "==") return BinaryOperator::EQUAL;
	else if (token == "!=") return BinaryOperator::NOT_EQUAL;
	else if (token == ">") return BinaryOperator::GREATER;
	else if (token == ">=") return BinaryOperator::GREATER_EQUAL;
	else if (token == "<") return BinaryOperator::LESS;
	else if (token == "<=") return BinaryOperator::LESS_EQUAL;
	else if (token == "in") return BinaryOperator::INCLUDE;
	else if (token == "+") return BinaryOperator::ADD;
	else if (token == "-") return BinaryOperator::SUBTRACT;
	else if (token == "*") return BinaryOperator::MULTIPLY;
	else if (token == "/") return BinaryOperator::DIVIDE;
	else if (token == "%") return BinaryOperator::MODULO;
	else if (token == "^") return BinaryOperator::EXPONENT;
	else if (token == "&&") return BinaryOperator::LOGICAL_AND;
	else if (token == "||") return BinaryOperator::LOGICAL_OR;
	else THROW_EXCEPTION(DataException, "Unknown operator: " + token);
}

shared_ptr<ExpressionNode> Expression::ParseOperand(const string& token) {
	if (token.length() >= 2 && token.substr(0, 2) == "$$") {
		string varName = token.substr(2);
		if (!varName.empty() && (isalpha(static_cast<unsigned char>(varName[0])) ||
			varName[0] == '_' || varName[0] == '(' ||
			(varName[0] & 0x80))) {
			// 最外层$$已经用于标记“这是变量”，但名字如果直接从$$(表达式)开始，
			// 展开器还需要这个标记来认出开头的动态段，给它补回去。
			if (varName[0] == '(') varName = "$$" + varName;
			return make_unique<VariableExpression>(varName);
		}
	}

	return ParseConstant(token);
}

shared_ptr<ExpressionNode> Expression::ParseConstant(const string& token) {
	if (token == "true") {
		return make_unique<ConstantExpression>(true);
	}
	else if (token == "false") {
		return make_unique<ConstantExpression>(false);
	}

	// 尝试解析为整数
	const bool allDigits = !token.empty() && all_of(token.begin(), token.end(), [](unsigned char c) { return isdigit(c) != 0; });
	if (allDigits) {
		if (token.length() > 1 && token[0] == '0') {
			// 带前导0的号码原样作为字符串(不能悄悄变成另一个数)。
			return make_unique<ConstantExpression>(token);
		}
		size_t pos = 0;
		int int_val = 0;
		if (!TryParseInt(token, int_val, &pos) || pos != token.length()) {
			return make_unique<IntegerLiteralOverflowExpression>(token);
		}
		return make_unique<ConstantExpression>(int_val);
	}

	// 尝试解析为浮点数
	{
		size_t pos = 0;
		double double_val = 0.0;
		if (TryParseDouble(token, double_val, &pos) && pos == token.length()) {
			if (token.find('.') != string::npos ||
				token.find('e') != string::npos ||
				token.find('E') != string::npos) {
				return make_unique<ConstantExpression>(double_val);
			}
		}
	}

	// 处理字符串
	string str_val = token;
	if (str_val.length() >= 2 &&
		((str_val.front() == '"' && str_val.back() == '"') ||
			(str_val.front() == '\'' && str_val.back() == '\''))) {
		str_val = str_val.substr(1, str_val.length() - 2);
	}

	return make_unique<ConstantExpression>(str_val);
}

bool IsOperatorChar(char c) {
	return c == '=' || c == '!' || c == '>' || c == '<' ||
		c == '+' || c == '-' || c == '*' || c == '/' ||
		c == '%' || c == '^' || c == '&' || c == '|';
}

bool IsSpaceChar(char c) {
	return isspace(static_cast<unsigned char>(c));
}
