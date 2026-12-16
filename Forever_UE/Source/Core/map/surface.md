# surface：六面样式

墙、地板、天花板都是薄盒子。`SurfaceStyle` 存一个盒子六个面的标签和材质，下标是 `SURFACE_SIDE`（0~3 同 `FACE_DIRECTION` 西东北南，4 上，5 下）。

- `OppositeFace(side)`：对面，`side ^ 1`。
- `SurfaceNames::Intern/Get`：标签和材质路径都登记成 16 位编号，面上只存编号；0=没有。一栋楼几千个面，路径却只有几十种，直接存字符串会很占内存。登记表只增不减，全程共用一张。
- `SurfaceStyle`：`GetTag/GetMaterial`、`SetAllTags`（六面同一个标签）、`HasMaterial`、`OverrideLike`（把和某个面同材质的面一起换掉，房间改自己的内墙面用）。

标签怎么来、材质怎么查见 `building.md`“六面标签”；存档格式见 `map.md`“六面材质”。
