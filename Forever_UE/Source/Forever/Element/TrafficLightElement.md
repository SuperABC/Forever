# TrafficLightElement.h / .cpp

## 职责

`ATrafficLightElement`：一个路口的全部红绿灯模型，由`UForeverTrafficLightFrameworkComponent`按距离生成/销毁、每帧推信号。父类是`ASceneElement`(见`SceneElement.md`)。

## 关键设计

- 流式距离在构造函数里设(父类的`loadDistance`=16000、`unloadDistance`=32000厘米，即160米生成、320米销毁)；水平距离、从玩家量到路口中心，由组件判断。
- 4个ISM：框架`SM_TrafficLight_Frame`和三个灯罩`SM_TrafficLight_Red/Yellow/Green`(都在`/Game/Asset/Roadnet/Traffic`，由`Tools/Internal/Props`的`fam_traffic.py`程序建模，真实尺寸、四个网格共用灯杆底部中心为原点，灯片朝-X；路径写在构造函数里)。每个灯在4个ISM里各有一个实例，变换相同(世界坐标)。
- 灯罩材质`MI_TrafficLamp_*`(父材质`M_TrafficLamp`)的发光=灯色×lerp(0, OnIntensity=100, 逐实例数据0)，lerp不截断：亮写`kLampLitValue`(100，发光强度约10000，工程曝光重，白天要这个量级才看得出)，灭写0。`Build`建完全灭；`RefreshSignals`按`JunctionTraffic::GetSignal(junctionId, 这个灯的路, now)`算每个灯的信号，变了才改那个灯三个灯罩的数据(绿=绿灯亮，黄=黄灯亮，红=红灯亮，`None`=全灭)。左右两个灯显示同一条路的信号。
- **夜里按曝光补偿**：实际写入的是`kLampLitValue × brightnessScale`。`brightnessScale`由组件按天空曝光算好、经`SetBrightnessScale`推过来(白天=1，夜里曝光EV比白天低12档，约1/4096)，变了就把亮着的灯罩重写一遍。不补偿时夜里自动曝光灵敏度高几千倍，发光10000的灯罩光晕糊成一个大光球(2026-11-28修)。
- 碰撞：框架`BlockAll`(挡相机弹簧臂和玩家)；灯罩不投影、无碰撞。自己不Tick。

## 依赖关系

- 依赖：`SceneElement.h`(父类)、Core `traffic/junction.h`(`JunctionTraffic::Signal`/`GetSignal`)。
- 被谁依赖：`UForeverTrafficLightFrameworkComponent`。
