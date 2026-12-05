# 五行斗诀(Wxdj)

一段短剧情：开局你操控何逸峰，站在城市中心一栋小楼的1楼房间里，随即进入"五行斗诀"回合制战斗小游戏，和对手比拼招式。
剧情本身写在脚本里，这组mod只提供那栋小楼和战斗小游戏。

## 安装

- **dll**：`config.json`的`dll_paths`加上`Wxdj.dll`所在目录(仓库里是`Forever_Mod/Wxdj/Cpp/x64/Release`)。
- **资源目录**：`resource_paths`加上两个目录：
  - `Forever_Mod/Wxdj/Resource`：楼层模板。
  - `Forever_Mod/Wxdj/Cpp/act`：战斗用的招式表和AI权重。
- **剧情**：
  - `story_scripts`里写`Forever_Mod/Wxdj/Resource/Wxdj.script`。
  - `main_story`写`script_empty`(这组没有自己的主线mod，用Empty组的通用主线)。
- **示例配置**：`Resource/config_wxdj.json`是一份完整配置，可以在菜单里用"读取配置"直接加载。
  里面写的是开发机上的绝对路径，放到别的目录要改；相对路径按`config.json`自己所在的目录解析。

## 通用参数

`config.json`里每个mod写成`"mod_id 参数..."`，比如`"building_wxdj --seed 42"`。这组mod都没有专有参数，只有游戏对所有mod都支持的通用参数：

| 参数 | 类型 | 作用 |
|---|---|---|
| `--seed N` | 非负整数 | 给这个mod的随机数定一个种子，同样的种子每次生成的结果一样。不写时由游戏统一安排。 |
| `--skip` | 开关 | 只对建筑/园区有效：不按位置要求主动摆放这种楼。 |

## `building_wxdj` 五行斗诀小楼

- **写在**：`building_mods`。
- **作用**：剧情开场用的那栋小楼，全城只有一栋，在城市正中心的地块上贴路摆放。它不会出现在别的地方。
- **参数**：无专有参数。可用`--seed`。**不要加`--skip`**：这栋楼只靠主动摆放才会出现，加了就整栋楼都不生成，剧情找不到楼。
- **使用前提**：
  - 路网要能产生"中心测试地块"(`AREA_TEST`)，比如Basic的`roadnet_jing`(井字路网)；用`roadnet_file`读地图文件时，文件里要有标成`AREA_TEST`的地块。没有这种地块时楼不生成。
  - 中心地块里剩下的空地要放得下这栋楼，放不下也不生成。
- **资源**：楼层模板`wxdj_fg+.layout`(1楼)、`wxdj_fu+-.layout`(2楼以上)，在`Resource/`里。
- **剧情脚本找它**：`record_object`的`kind`写`building_wxdj`就能拿到这栋楼的地址(见`Wxdj.script`)。

## `puzzle_wxdj` 五行斗诀战斗

- **写在**：`puzzle_mods`。
- **作用**：回合制战斗小游戏，你对售货员。可以出单招/双招、积攒或释放真气炸弹、跳过；一方阵亡后显示结果，点"关闭"结束。对手由训练好的AI出招。
- **参数**：无专有参数。可用`--seed`。
- **资源**：
  - `xiaohua.txt`(招式表)和`ai_weights_pvp.bin`(对手AI)，都在`Cpp/act/`，所以`resource_paths`里要有这个目录。
  - 招式表找不到时画面上只写一行"招式数据加载失败"，并按失败结束；AI权重找不到时对手改成随机出招。
- **剧情脚本里怎么用**：
  - 启动：`{ "type": "start_puzzle", "puzzle": "\"puzzle_wxdj\"", "param": "\"elem=金木 enemy_elem=水\"" }`。
    `param`可省略。它是表达式，所以字面量要再套一层引号。里面用空格分开两项：
    - `elem=`：你的五行属性，金木水火土里任意几个字的组合。
    - `enemy_elem=`：对手的五行属性，写法同上。
    - 不写就是无属性。
  - 结束：触发`puzzle_result`事件，用`$$local.result`读结果：`1`胜利，`-1`失败(包括同归于尽和招式表加载失败)，`0`中途退出。

## 资源文件(`Resource/`)

- `Wxdj.script`：主线剧情。开局找到`building_wxdj`的地址，生成何逸峰并传送到1楼房间，交给你操控，随后启动`puzzle_wxdj`。
- `wxdj_fg+.layout`/`wxdj_fu+-.layout`：小楼的1楼和2楼以上模板。没有电梯，也没有楼内行人导航，路人走不进这栋楼。
- `config_wxdj.json`：完整的示例配置。
