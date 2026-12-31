# ForeverAvatarSubsystem（市民头像与身体加载）

市民头像是磁盘上的 128x128 PNG，运行时按需读成 `UTexture2D` 贴到头像方块上，**不导入成 UE 资产**；市民的`avatar`也可以指定骨骼网格作为身体。

## 文件布局

`Resource/Avatars/male/*.png`、`Resource/Avatars/female/*.png`，由 `Tools/Internal/AvatarGen` 生成（生成物不进 git，见该目录 README）。
`Resource/` 打包时是 junction（`pak.bat`），放进去自动随包，不需要 cook/NonUFS 配置。
**每张自动头像的年龄标注在文件名里**：`a{年龄}_{编号}.png`，如 `male/a023_01234.png`。子系统启动时扫描每个性别目录的顶层 PNG，只解析`a`后、`_`前的数字年龄，解析不出来的文件不当自动头像用（不读图、不递归子目录），所以不需要清单文件。
脚本指定的自定义头像放在头像根目录下的相对子路径，如 `Resource/Avatars/custom/hero.png`（传给`LoadAvatar`的是相对路径`custom/hero`，它自己补`.png`；路径里不允许 `..`）。

## 选哪一张

`GetCitizenAvatar(citizen, now)`：（`now` 是当前游戏日期，由调用方传入，年龄按生日算）
1. `Citizen::GetAvatar()` 非空 → 调`LoadAvatar(avatar)`：以 `/` 开头则当作UE资产对象路径（如mod插件里的 `/Yuanshen/kong.kong`），用 `LoadObject<UTexture2D>` 加载；否则读 `Resource/Avatars/<avatar>.png`；加载失败打警告并回退到自动头像；
2. 自动 → 在**该性别、该年龄段**的头像集合里挑：年龄 = `citizen->GetAge(now)`（按生日），落到年龄段（0-5、6-12、13-17、18-29、30-44、45-59、60-74、75+，边界必须和 `Tools/Internal/AvatarGen/generate.mjs` 的 `BANDS` 一致，代码里是 `kBandMax`），再用 `Citizen::GetAvatarIndex() % 段内张数` 取一张。`avatarIndex` 在 Core 里随机并随存档保存，所以同一个市民读档前后头像不变；年龄在段内增长时头像不变，跨段才换（"长大了"）。该段没有图时取年龄最接近的一张。
没有头像目录/文件读取失败 → 返回 nullptr，调用方（`ACitizenElement::Init`，实际在`SetupAppearance`）保持角色默认头像。

## 缓存

LRU，最多 512 张。市民按距离流式生成/销毁，附近市民反复进出范围时命中缓存。贴图被角色的 `avatarTexture`（UPROPERTY）引用着，缓存淘汰不会让正在用的贴图消失，只是之后再取要重新读盘。失败过的路径记在 `missing` 里不再重试。
读盘 + 解码用 `FImageUtils::ImportBufferAsTexture2D`，单张 128x128 开销很小，在 `ACitizenElement::Init`（`SetupAppearance`）里同步完成。
子系统是GameInstance级的、跨局保留，但**失败记录不能跨局**：`AForeverFrameworkActor::BeginPlay`调`ResetForNewGame()`清空`missing`，并删掉`bodies`里值为空的条目；成功缓存继续保留。否则第一局文件缺失/对应mod没启用时失败过的路径，后来补齐了也会被永久判成缺失。

## avatar是骨骼网格

市民的`avatar`除了头像图片，也可以是`/`开头的骨骼网格路径(完整对象路径或只写包路径都行)。`GetCitizenBody(citizen)`返回这个骨骼网格，不是骨骼网格(是贴图、加载不到、或没指定)返回nullptr；结果按路径缓存(包括加载失败的nullptr)，不淘汰。
调用方(`ACitizenElement::SetupAppearance`)拿到骨骼网格并`ApplyCustomBody`成功后就不再调`GetCitizenAvatar`，所以不会把骨骼网格路径当贴图去加载、也不会报"找不到头像"。骨骼对不对得上由`AForeverCharacter::ApplyCustomBody`查。

## 加载阶段预热

`AForeverFrameworkActor`的“预热市民”格调`WarmUpCitizenBodies(populace)`：把`AForeverCharacter`默认的男(Manny)/女(Quinn)身体网格，以及`Populace::GetCitizens()`里每个市民实际用到的`avatar`骨骼网格（scheduler的`SetCitizen`填的或`spawn_npc`覆盖的都算）全部走`GetCitizenBody`加载进`bodies`缓存。编辑器里再用`FSkinnedAssetCompilingManager::FinishCompilation`等这些骨骼网格编译完，打包版直接加载即可。这样第一次有市民生成时不用同步加载/等编译自定义骨骼模型。
