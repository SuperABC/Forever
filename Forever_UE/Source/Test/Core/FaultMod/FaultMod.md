# FaultMod (fault_mod.cpp / FaultMod.vcxproj)

## 职责

CoreTest fault 套件专用的 mod dll(2026-12-14)，只给测试用，不进任何游戏 config。用来验证异常真的从 mod dll 里抛出、穿过 dll 边界到宿主这一段(以前用测试工厂里的假 mod，不经过 dll，覆盖不到)。

- 只有一个地形 mod `terrain_fault`：`DistributeTerrain` 一进来就 `THROW_EXCEPTION(DataException, ...)`。地形是世界生成的第一步，抛了以后后面的城市生成都不跑，检查很快。
- 和普通 mod dll 一样用 `FOREVER_MOD_BIND_HOST`、导出 `GetModDependencies`/`GetModTerrains`/`RegisterModTerrains`/`FinishModTerrains`，静态链接 Dependence。

## 输出位置

`Forever_UE/x64/FaultMod/FaultMod.dll`(Debug 在它下面的 `Debug/`)。**必须在所有 `dll_paths` 之外**：游戏和测试的 config 都递归扫 `Forever_UE/x64/Release`，放进去就会被当成普通 mod 加载，启用了就会让生成失败。CoreTest 按自己 exe 的位置找它(`x64/Release/CoreTest.exe` 的上一级 + `FaultMod`)。

## 谁用

`suite_fault.cpp` 的 `CheckExceptionFromModDll`(父进程)：写一份只有 `dll_paths=[x64/FaultMod]`、`terrain_mods=[terrain_fault]` 的 config，`LoadTestConfig` 后建一张 16×16 的 `Map` 调 `InitTerrains`，检查：
- 宿主 `catch (const DataException&)` 按类型接得住；
- 统一接法(`GuardCall`)归类为数据错误、指名 `terrain_fault`、消息完整、抛出位置指向 `fault_mod.cpp`；
- `Registry::UnloadMods` 卸掉 dll 以后报告仍完整(字符串是宿主自己的拷贝)。

最后把 config 还原成测试 config。见 `Source/Test/README.md` 的 fault 条目。

## 构建

在 `Source/Test/Core/CoreTest.sln` 里(项目 `FaultMod`，依赖 Dependence)，`build.bat` 编 CoreTest.sln 时一起编。
