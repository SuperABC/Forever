#pragma once

// 门的公共登记：自制的门网格(/Game/Asset/Door/Mesh，Tools/Internal/Props/fam_door.py) + 不用动画蓝图的门动画
// (/Script/Forever.DoorNativeAnimInstance)。门洞标签由 Tools/Internal/Building/tag_layouts.py 按几何打，见 door_style.md。

#include "map/feature.h"

#include <string>
#include <unordered_map>

namespace door_style {
	inline DoorSpec Make(const char* mesh, bool lift = false) {
		DoorSpec spec;
		spec.mesh = std::string("/Game/Asset/Door/Mesh/") + mesh + "." + mesh;
		spec.animClass = "/Script/Forever.DoorNativeAnimInstance";
		spec.thicknessFollowsHeight = lift;      // 上掀门：厚度跟高度一起缩放，翻起来不变形
		if (lift) spec.openSeconds = 1.6f;
		return spec;
	}

	// 标签 -> 门。建筑mod和房间mod都用这一份；房间mod没登记的标签Core会退回建筑mod的。
	inline void Register(std::unordered_map<std::string, DoorSpec>& specs) {
		DoorSpec home = Make("SKM_Door_Home");          // 住宅入户门：只有门框和一扇门(网格1.2x2.4米)，门洞固定2x3米，网格按门洞缩放
		home.fixedWidth = 0.2f;
		home.fixedHeight = 0.3f;
		specs["home"] = home;
		specs["plain"] = Make("SKM_Door_Home");          // 只有门框和一扇门的平板门(网格同入户门)，不固定尺寸，网格按门洞缩放；别墅的房门用它
		specs["room"] = Make("SKM_Door_Room");           // 室内房门、店铺后门
		specs["office"] = Make("SKM_Door_Office");       // 办公室门
		specs["terrace"] = Make("SKM_Door_Terrace");     // 通露台的玻璃门
		specs["exit"] = Make("SKM_Door_Terrace");        // 通室外的侧门(单开玻璃门)
		specs["entrance"] = Make("SKM_Door_Entrance");   // 建筑主入口(双开玻璃门)
		DoorSpec garage = Make("SKM_Door_Garage", true); // 车库上掀门：门洞固定6米宽(模板里的车库开口有十几米，整面拉伸太难看)
		garage.fixedWidth = 0.6f;
		specs["garage"] = garage;
	}

	// 园区大门(铁艺双开，网格标称8米宽、2.6米高；园区门没有洞高，高度跟宽度一起缩放)。
	inline DoorSpec Gate() {
		DoorSpec spec = Make("SKM_Door_Gate");
		spec.openSeconds = 1.2f;
		return spec;
	}
}
