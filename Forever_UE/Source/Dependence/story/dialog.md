# dialog.h / dialog.cpp

## 职责

三个类`Option`/`Section`/`Dialog`，`Condition`字段统一是`std::string`（DSL源码文本，
`EvaluateExpressionBool`现场求值）。

## 指针语义（延迟求值 + 引用约定）

和`Change`/`Event`一样，**Dialog本体只在`Milestone`里持有一份**（`Milestone::dialogs`拥有
所有权，析构时delete），别处（`Option::dialogs`、`Script::MatchEvent`返回的`ScriptAction`）
一律用裸指针引用，绝不delete。分支选项里嵌套的`dialogs`/`changes`本体（`Script::BuildDialogs`
解析时`new`出）不在`Milestone`的顶层列表里，由包含该分支段的`Dialog`在析构时递归`delete`——`Option`是被拷贝的值类型，
不能由它释放。载入中途抛异常(嵌套内容还没交给`Dialog`)时由`Script::BuildDialogs`的guard释放，见`Core/story/script.md`"载入失败的回收"。

## 语音(`voice`)

求值结果以`/`开头=UE声音资产路径(`/Game/...`、mod插件`/<Mod>/...`)，否则=config的`resource_paths`里的`.wav`/`.ogg`文件名(带扩展名)，空=没有语音。和其它字段一样是表达式，字面量要带内层引号：`"voice": "\"greeting.ogg\""`。UE层播放规则：前台台词显示时开始播2D语音，换句/显示选项/对话结束时停；后台台词也是2D，显示时长优先按语音时长、没有语音才用`background`秒数，切下一句时停。解析、解码和缓存见`Source/Forever/Player/ForeverVoiceSubsystem.md`，播放见`ForeverStoryFrameworkComponent.md`"对话语音"。

## 延迟求值

`Section`的四个台词字段（`speaker`/`content`/`label`/`voice`）存成未解析的DSL源码字符串
（`speakerExpr`等，`std::string`类型——命名带`Expr`后缀不代表类型是`Expression`，见
`change.md`"字段类型是`std::string`"一节），只有调用`EvaluateText(context)`时才用
`EvaluateExpression`现场`Parse`+求值、写入内部缓存`speaking`（`GetSpeaking()`读这个缓存）。
关键是`Dialog::GetDialogs() const`**每次返回的是`Section`的拷贝**（不是引用）——调用方在
这份拷贝上调`EvaluateText`，不会污染`Dialog`本体持有的未求值版本。这样同一个`Dialog`被反复
触发/播放时（比如可重复触发的milestone，或Option里的`dialogs`被多次引用），每次都会用当时
最新的变量值重新求值，而不是复用第一次求值的结果——这是"延迟求值"的核心：不是"晚一点求值"，
而是"每次用的时候才求值，且用当次最新状态"。

## 后台对话

普通台词`Section`有一个`background`(秒，默认0)：大于0时是后台对话，由`Script::BuildDialogs`从JSON的`"background"`读入，展示规则见`Source/Forever/Framework/ForeverStoryFrameworkComponent.md`"后台对话"。分支选项段恒为0。

## 打断(`interrupt`，2026-11-30)

普通台词`Section`有一个`interrupt`(bool，默认false)，由`Script::BuildDialogs`从JSON的`"interrupt"`读入。和`background`一样是JSON字面量(`true`/`false`)，不是表达式。为true时，这句**轮到它时**不等别的对话，被打断的那句塞回队列。同一个Dialog里仍按顺序走，它前面的条目要先走完：
- Dialog开头连续标了的几句，入队时直接插到前台队头。正在显示的前台台词或分支被挤到后面，之后从头重新显示。
- 后台台词轮到它时(本Dialog前面的前台都播完)不排到后台队尾，而是打断正在播的后台台词：那句剩余不到2秒就直接作废，否则塞回队列，之后按剩余时长接着播。
- 例：`f1 f2 b3(interrupt)`要等f1、f2播完，b3才去打断后台。

按句生效：没标的句子照常排队。分支选项段没有这个字段，恒为false，但可以被打断。展示规则见`ForeverStoryFrameworkComponent.md`"打断"。

## 历史记录(`record`，2026-12-13)

`Dialog`、台词`Section`和每个`Option`都有一个`record`(bool，默认true)，由`Script::BuildDialogs`从JSON的`"record"`读入。和`background`/`interrupt`一样是JSON字面量，不是表达式：
- Dialog：`{ "condition": ..., "record": false, "list": [...] }`
- 台词：`{ "speaker": ..., "content": ..., "record": false }`
- 选项：`{ "condition": ..., "option": ..., "record": false, "dialogs": [...], "changes": [...] }`

实际记不记进对话历史，是自己和外面每一层的`record`取"与"：Dialog为false时里面什么都不记；台词为false时这一行不记；选项为false时这个选项本身不出现在历史的选项列表里，它下面dialogs里的一切也都不记；再往下嵌套照此类推。分支在JSON里是数组，挂不了字段，所以分支段本身没有这个开关，由各个选项自己决定。记录规则见`Core/story/dialog_history.md`和`ForeverStoryFrameworkComponent.md`"对话历史"。

## `label`/`voice`可以不写

台词的`label`和`voice`可选，不写就是空(没有标签、没有语音)：JSON缺字段时`AsString()`返回空串，空表达式求值为空串、不报警告。`speaker`、`content`照常要写。2026-12-13起仓库里的脚本已经删掉了只写了空值的`"label": ""`/`"voice": ""`。

## 跳时间会清掉对话(写脚本时注意)

开始跳时间(睡觉、jump_time、强制睡觉、死亡复活)时，UE层清掉所有正在排队的前景和背景对话，不广播speaking_finish(被清掉的标签当没说完)。清掉的内容在对话历史(H键)里查得到。所以带选项的对话这样设计：**只在玩家选了选项之后、或者speaking_finish之后，再把这次对话的option清掉**(remove_option)。这样对话进行到一半被跳时间打断，玩家回去重新点一次就能从头开始。见`ForeverStoryFrameworkComponent.md`"跳时间清空对话"。

## 分支选项

`Section::IsBranch()`区分普通台词段/分支选项段。选中逻辑不在`Dialog`/`Section`/`Option`身上（保持职责单一），由调用方
`UForeverStoryFrameworkComponent::EnqueueDialog`处理：对每个`Option`先按`condition`过滤（求值为假的选项不出现），文本用
`EvaluateExpression`求值；全部选项被过滤掉则整个分支跳过。`Dialog`自己的`condition`为假时整段不展示。

## 依赖关系

- 依赖：`common/utility.h`、`common/error.h`、`expression.h`
  （`EvaluateExpression`/`EvaluateExpressionBool`）、`change.h`（`Option::changes`）。
- 被谁依赖：`Core/story/milestone.h`（`Milestone::dialogs`）、`Core/story/script.h`
  （`Script::BuildDialogs`/`MatchEvent`）、`Dependence/story/script_mod.h`（`ScriptAction`
  variant的`const Dialog*`分支）、`Forever/Framework/ForeverStoryFrameworkComponent.cpp`
  （展示对话）。
