# utility.h / utility.cpp

## 职责

提供跨全部domain复用的原语——`ValueType`（脚本引擎的值类型，
`std::variant<int, double, bool, std::string>`）及其与字符串的相互转换（`ToInt`/`ToDouble`/
`ToBool`/`ToString`/`FromString`）、`Container`键值查询接口、`Time`日期时间类、`Counter`倒计时
计数器、`debugf`调试输出、`GetRandom`/`GetRandomNormal`随机数。`story/expression.h`（脚本
表达式引擎）、`map/geometry.h`（几何原语）都直接依赖这里的`ValueType`/`OBJECT_HOLDER`宏。

## 关键设计

- **头文件不`#include <windows.h>`/`<strsafe.h>`**(`.cpp`现在也不用了)。这个头文件会被`expression.h`/`geometry.h`间接include，进而被
  `script_mod.h`等Dependence层Mod接口headers传递依赖，最终被`Forever_Mod`下的Mod DLL和
  UE侧`Forever`模块都间接include——和`Core/common/loader.md`"头文件不
  `#include <windows.h>`，句柄只在.cpp里出现"的约定一致，避免和UE的`CoreMinimal.h`宏
  冲突。
- **`ValueType`是脚本引擎的核心值类型**——`story/expression.h`的`ExpressionNode::Evaluate`、
  `Container::FindValue`/`SetValue`都以它为载体，`FromString`会自动推断字面量类型（布尔/
  整数/浮点/字符串），`ToString`对浮点数用`std::to_chars`的最短、能无损读回同一个double的十进制表示（`5.0`输出`5`，`2.5`输出`2.5`，`-0.0`输出`0`），脚本的字符串拼接、比较、数组和变量名展开都用这一份。存档按类型下标+二进制值写变量，不经过`ToString`。
- **`Container`不按值过DLL边界传`ValueType`**：实现在宿主（`Script`），mod通过虚函数调用。
  `FindValue(name)`返回容器自己持有的那个值的`const ValueType*`（没有这个变量=`nullptr`），调用方只读，
  要留着就自己拷一份——拷贝发生在调用方那一侧，用的是调用方自己的分配器；`SetValue(name, const ValueType&)`
  由容器自己拷一份存起来。不能改回"按值返回/按值传参"，也不能改成"按引用输出参数"：值是超过15字符的字符串时，
  这两种写法都是宿主分配、mod释放（或反过来），见`AGENTS.md`第4节。
  `RemoveValue(name, recursive)`把变量整个去掉；`recursive=true`时连同名字以`name.`或`name[`开头的变量一起删(展平出来的子变量，`remove_value`的`recursive`选项和`request_get`清旧结果用)，只是前缀相同的`name_x`不算。
- **`OBJECT_HOLDER`/`COSTOM_INIT`/`COSTOM_RUNTIME`是纯标记宏**（定义为空），用于在声明处
  标注"这个指针成员持有对象所有权"之类的语义，不影响编译，纯粹给读代码的人看。
- **`GetRandomExponential(cap)`/`MaxRandomExponential(cap)`**(2026-12-15)：期望1的指数分布随机，封顶cap倍后整体除以`1−e^(−cap)`，平均仍是1，最大`cap/(1−e^(−cap))`。cap<=1不抽随机、返回1。
- **`GetRandomNormal(mean, stddev)`**：正态分布随机浮点数，和`GetRandom(int)`一样先看随机作用域(有流就用Box-Muller，固定消耗2次抽取)，没有才退回现场构造`mt19937`+`normal_distribution`。给
  `Populace`生成市民`Personality`（-1到1正态分布）+四类人际关系的`Relation`数值用，见
  `Source/Core/populace/populace.md`"四类人际关系生成"一节。
- **`Time`不依赖`<chrono>`做内部存储**，全部用年/月/日/时/分/秒/毫秒整数字段+手写的进位/借位
  归一化逻辑（`NormalizeTime`），构造函数支持解析ISO 8601、中文（`YYYY年MM月DD日`）、美式
  （`MM/DD/YYYY`）及纯时间等多种字符串格式，供story脚本里写时间字面量时随意选一种熟悉的格式。中文格式年份允许1~4位，
  时间部分既可以是`HH:MM:SS`也可以是`H时M分S秒`，所以`0年1月1日0时0分4秒`可以表示相对时长（`create_timer`用）；
  所有格式都不匹配时抛异常。`operator+`/`operator-`是各字段分别加减再归一化，不是日历意义的时间差。
- **`debugf`(2026-11-25重做)**：`debugf(DebugLevel level, const char* format, ...)`，级别是`Log`/`Warning`/`Error`。
  它只负责格式化，文本交给当前的**输出函数**(`DebugSink`，普通函数指针`void(*)(DebugLevel, const char*)`)：
  - **默认写标准错误**，前面带`[Log]`/`[Warning]`/`[Error]`。CoreTest/ModTest/ModHost这类不带UE的控制台程序不用做任何设置
    就能看到Core和mod的日志——这是`debugf`存在的目的。
  - 宿主用`SetDebugSink`换掉：UE的Forever模块在`StartupModule`里换成打`UE_LOG(LogForeverCore, ...)`的函数，日志进`Forever.log`。
    传`nullptr`恢复默认。指针是`atomic`，换和调用可以不在同一个线程。
  - **每个mod dll各有一份自己的`debugf`和输出函数指针**(Dependence是静态库)。宿主加载dll后通过`BindModHost`把自己的
    输出函数交过去(`common/mod.h`)，mod里的`debugf`才进宿主的日志；没绑的dll走默认的标准错误。
  - 调用方的格式串习惯以`\n`结尾，消息文本里不再写`Warning:`/`Log:`前缀(级别是参数)。输出函数可能在任意线程、
    从任意dll被调用，只能做线程安全的事。
  - 以前是`OutputDebugStringA`，只有挂调试器才看得到，控制台程序和`Forever.log`里都没有。
- **`Time::DifferenceInSeconds`的符号方向**：`this`比`other`早时必须返回正数——唯一
  调用方`Traffic::Tick`里`if (delta > 0.0) elapsedSeconds += delta;`依赖这个方向，符号
  反了会导致`elapsedSeconds`永远停在初始值不动，表现为"公交车/火车/飞机生成之后位置再也
  不变"，排查记录见`Source/Core/traffic/route.md`"`Time::DifferenceInSeconds`"一节。

- **`GetRandom(Time, Time)`**：返回[begin,end]内随机一天（时间部分归零到0点），begin>end会自动交换。
- **`GetRandom(int range)`**：返回[0,range-1]，range<=0时返回0。有随机作用域(`RandomScope`)时从当前种子流取(可复现)，没有作用域才退回每次现场构造`mt19937(random_device)`的不可控随机，详见`random.md`。
- **`ToInt`/`ToDouble`/`ToBool`对string分支有既定取值**：数值转换返回0，`ToBool`空串false、非空true，调用方可以依赖。

## 依赖关系

- 依赖：`error.h`（`THROW_EXCEPTION`，`Time`字段校验失败、时间字符串解析不了时抛`DataException`；
  不想抛异常的调用方用`Time::TryParse`、`TryParseInt`、`TryParseDouble`）。`.cpp`只用标准库。
- 被谁依赖：`story/expression.h`（`ValueType`）、`map/geometry.h`（`OBJECT_HOLDER`宏、
  `GetRandom`）、Core层各domain代码（`Time`常被城市模拟里的日程/日历系统使用）。
