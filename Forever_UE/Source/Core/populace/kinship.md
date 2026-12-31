# kinship.h / kinship.cpp

## 职责

亲属和恋爱关系的公共小工具，开局生成人口(`populace.cpp`)和运行时人口推进(`demography.cpp`)共用。

## 函数

- `RandomizeKinshipRelation(citizen, otherName)`：给亲属关系随机初始化关系值(clamp到[0,1])。
- `DatingHazardForAge(age)`：按年龄递减的"这一年开始一段新恋情"的基础年概率，开局恋爱史和运行时每天配对共用(运行时除以365摊到每天)，见`populace.md`"四类人际关系生成"、`demography.md`"配对"。
- `IsCloseRelative(a, b)`：两人是否已经是亲属(扫a的experiences里有没有指向b的`KinshipExperience`)，配对时排除近亲。
- `LinkKin(a, b, aSeesB, bSeesA, beginYear)`：互相写上亲属关系，双方各加熟人(KINSHIP)、随机关系值、一条`KinshipExperience`；`aSeesB`是b相对a的身份(比如a是父母时传`RELATIVE_CHILD`)。调用顺序和开局生成时一样(先a后b)，所以随机流的消耗顺序一致。

## 依赖关系

- 依赖：`class.h`、`populace/experience.h`(`RELATIVE_TYPE`、`KinshipExperience`)、`populace/citizen.h`。
- 被谁依赖：`populace.cpp`、`demography.cpp`。
