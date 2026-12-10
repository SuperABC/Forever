#pragma once

// 蓝图接口版本：mod插件里的蓝图(cook进mod的pak)能用到的主程序UE类、属性、函数的版本号。
// 规则(同Dependence的FOREVER_DEPENDENCE_VERSION，见CONVENTIONS.md第3节)：改了Source/Forever里任何蓝图可见的东西
// (UCLASS的Blueprintable/BlueprintType类、BlueprintCallable/BlueprintPure/BlueprintNativeEvent/BlueprintImplementableEvent
// 函数的名字或参数、BlueprintReadWrite/ReadOnly/EditAnywhere属性的名字或类型、蓝图可见的结构体/枚举)，或者删了/改名了
// 这样的类，就在同一次提交里把这个数加1。只加新东西(新类、新函数)可以不加。
// mod的pak.bat把打包时的版本号写进pak里的FOREVER_BLUEPRINT_VERSION_FILE；打包版的主程序挂载mod的pak时读它，
// 和自己的不一样(或者没有这个文件)就拒绝挂载，见ForeverModSubsystem.md"蓝图接口版本"。
// 这个头文件也被脚本按文本读(Forever_UE/Tools/ModSDK/export_sdk.ps1、mod迷你工程的update_forever_binaries.ps1)：
// 下面这行必须保持"#define FOREVER_BLUEPRINT_VERSION <整数>"的写法。
#define FOREVER_BLUEPRINT_VERSION 2

// pak里记版本号的文件名(在插件Content目录的根上，内容就是一个整数)。
#define FOREVER_BLUEPRINT_VERSION_FILE TEXT("ForeverBlueprintVersion.txt")
