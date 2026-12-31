# DialogVoice

给`.script`里的对话台词批量合成语音，并把文件名回写进每一句的`voice`字段。游戏按`voice`在`resource_paths`里找文件播放(`Source/Forever/Player/ForeverVoiceSubsystem.md`)。只用Python标准库，不用装包。

## 用法

```
python dialog_voice.py <script或目录>... --voices <voices.json> [--backend azure|dummy] [--out <目录>]
                       [--format mp3|wav] [--dry-run] [--prune] [--delay 秒]
```

- 新手教学：
  ```
  set AZURE_SPEECH_KEY=<密钥>
  set AZURE_SPEECH_REGION=<区域，比如eastasia>
  python Forever_UE/Tools/Internal/DialogVoice/dialog_voice.py Forever_Mod/Tutorial/Resource --voices Forever_UE/Tools/Internal/DialogVoice/voices_tutorial.json --prune
  ```
  语音写进`Forever_Mod/Tutorial/Resource/Voice/`(默认`<脚本所在目录>/Voice`，在`resource_paths`里，会被递归扫到)。
- `--dry-run`：不合成、不改脚本，只报告多少句已经有语音、多少句要新生成、哪些句子跳过。不需要密钥。
- `--prune`：删掉输出目录里属于这批脚本(文件名以`<脚本名>_`开头)但已经没有台词引用的旧语音(改过台词、换过音色之后用)。
- `--backend dummy --format wav`：离线占位，按字数生成一段很轻的哔声，用来在没有密钥时验证整条流程。哈希里含后端名，之后换成azure跑会生成新文件，`--prune`清掉占位文件。
- `--delay`：azure两次请求之间至少隔几秒，默认3.2(免费层每分钟20次)；遇到429会退避重试。

## 怎么工作

1. 扫描每个`.script`里所有同时有`speaker`和`content`的对象：前台/后台台词、分支选项里嵌套的台词都算。脚本允许`//`注释和尾逗号。
2. **只给纯字面量台词配音**：`content`整个是一个`"\"...\""`字符串才合成；带拼接/变量的(`"\"你拿了\" + $$local.score + \"分！\""`)运行时才知道内容，跳过并在最后列出文件和行号。想给它们配音就把台词改成不带变量的写法。
3. 说话人：`speaker`是字面量就用里面的名字；是表达式(比如角色自己脚本里的`$$self.name`)就查`voices.json`的`aliases`(按脚本文件名)。找不到音色的说话人跳过并列出。
4. 文件名`<脚本名>_<哈希>.<扩展名>`，哈希包含后端、音色设置(voice/style/rate/pitch)、格式和台词文字：内容不变就复用已有文件，不重复合成；改了台词或音色会生成新文件(旧的用`--prune`清)。
5. 回写只改`voice`的值，写成带内层引号的表达式`"voice": "\"tutorial_xxxx.mp3\""`；对象里没有`voice`就在最后一个字段后面补一个。原文件的注释、缩进、换行、BOM都保留。

## voices.json

```json
{
	"default": { "voice": "zh-CN-XiaoyiNeural", "rate": "+0%" },
	"speakers": {
		"林夏": { "voice": "zh-CN-XiaoxiaoNeural", "style": "friendly", "rate": "+5%", "dummy_pitch": 260 }
	},
	"aliases": { "tut_guide": { "$$self.name": "林夏" } }
}
```

- `voice`：Azure神经音色名；`style`(可选)：SSML的`mstts:express-as`风格，音色不支持的风格Azure会忽略；`rate`/`pitch`(可选)：SSML prosody。
- `default`：`speakers`里没列的说话人用它；去掉`default`则没列的说话人不配音。
- `dummy_pitch`：只给dummy后端用，区分不同说话人。
- 新手教学的配置是`voices_tutorial.json`(林夏、陈安、周强、吴明，其余用默认音色)。

## 申请Azure密钥

1. 没有Azure账号就先注册：打开 https://azure.microsoft.com/free ，用微软账号登录，按提示验证手机和银行卡(只做身份验证，F0免费层不扣费)。中国大陆的世纪互联版Azure(portal.azure.cn)是另一套账号，下面以国际版为准。
2. 打开 https://portal.azure.com ，左上角"创建资源"，搜索"Speech"(语音服务，属于Azure AI services)，点"创建"。
3. 填表：
   - 订阅：选你的订阅(免费账号就是那个默认订阅)。
   - 资源组：点"新建"，随便起个名字，比如`forever-voice`。
   - 区域：选离你近的，比如`East Asia`(香港)或`Southeast Asia`(新加坡)。记下它对应的区域代码，比如`eastasia`、`southeastasia`。
   - 名称：全局唯一的名字，比如`forever-voice-<随便几个字母>`。
   - 定价层：选`Free F0`(每月50万字符神经音色；每个订阅每个区域只能有一个F0资源)。
4. "查看+创建" → "创建"，等部署完点"转到资源"。
5. 左侧菜单"资源管理"下的"密钥和终结点"：复制"密钥1"和"位置/区域"。
6. 在本机设环境变量(密钥不要发给别人、不要写进仓库)，然后重开终端或重启应用才生效：
   ```
   setx AZURE_SPEECH_KEY "<密钥1>"
   setx AZURE_SPEECH_REGION "<区域代码，比如eastasia>"
   ```
7. 先`--dry-run`看一眼要生成多少句，再去掉`--dry-run`正式跑。门户界面的菜单名可能随版本略有不同，找"语音服务/Speech"和"密钥和终结点/Keys and Endpoint"就行。

## 平台

Azure Speech免费层(F0)每月50万字符神经音色，免费层也允许商用，新手教学全部台词只有几千字。在Azure门户建一个Speech资源(定价层选F0)，拿到密钥和区域填进环境变量，密钥不要写进仓库。换成别的平台只要在`dialog_voice.py`里照`AzureBackend`加一个类(`synthesize(text, voice, path)`)，登记进`BACKENDS`。

## 验证(2026-11-29)

在新手教学脚本的副本上用dummy后端跑过：106句台词，104句生成并回写`voice`，2句因为带变量跳过(电梯那句带楼层、做汉堡那句带分数)；再跑一次全部命中缓存、0处修改；回写后的脚本仍能通过校验；缺`voice`字段的对象会补上，没有音色的说话人会列出来。azure后端没有密钥，没实测。

2026-11-29 用Azure(eastus，F0)给新手教学实跑：106句里104句生成(3MB mp3，`Forever_Mod/Tutorial/Resource/Voice/`)并回写`tutorial.script`/`tut_guide.script`，2句带变量跳过。中途遇到一次连接超时，加了网络错误/5xx的退避重试后重跑，已生成的文件全部复用。
