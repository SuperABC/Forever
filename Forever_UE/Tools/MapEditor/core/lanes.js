// 车道(road.lanes)的界面模型(纯逻辑，无DOM)：行车道组合下拉 + 左/右停车、左/右人行道四个开关。
//
// road.lanes = [右车行, 右停车, 右人行, 左车行, 左停车, 左人行]。"右"=沿 a→b 前进方向的右手边(side0，通行方向 a→b)，
// "左"=另一侧(side1，通行方向 b→a)；和名字里的"左x右y"(道路在屏幕上从下往上走时的左/右)一致。
// default 资产支持每侧 车行0~3、停车0/1、人行0/1，有停车道的一侧必须有车行道，至少一侧有车行道，共192种，游戏里都有对应资产。
// 旧编辑器把48种(两侧都有人行道)全列在一个下拉里；现在下拉只列15种行车道组合，停车道/人行道各用复选框。
(function (root) {
	const ME = root.ME = root.ME || {};

	// 行车道组合：[{right, left, name}]，先双向后单行、车道数从少到多；下标0=默认的双向2车道。
	const DRIVE_COMBOS = (() => {
		const all = [];
		for (let right = 0; right <= 3; right++) for (let left = 0; left <= 3; left++) if (right || left) all.push({ right, left });
		const key = (c) => [(c.right && c.left) ? 0 : 1, c.right + c.left, c.left, c.right];
		all.sort((x, y) => { const a = key(x), b = key(y); for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return a[i] - b[i]; return 0; });
		for (const c of all) {
			c.name = c.right && c.left ? `双向${c.right + c.left}车道(左${c.left}右${c.right})` : `单向${c.right + c.left}车道(${c.right ? 'a→b' : 'b→a'})`;
		}
		return all;
	})();

	// lanes → {right, left, parkRight, parkLeft, walkRight, walkLeft}
	function laneFlags(lanes) {
		return { right: lanes[0], left: lanes[3], parkRight: lanes[1] > 0, parkLeft: lanes[4] > 0, walkRight: lanes[2] > 0, walkLeft: lanes[5] > 0 };
	}
	// 反过来；某侧没有车行道时该侧停车道强制为0(资产里没有这种组合)。
	function lanesFromFlags(f) {
		const right = Math.max(0, Math.min(3, f.right | 0)), left = Math.max(0, Math.min(3, f.left | 0));
		return [right, right && f.parkRight ? 1 : 0, f.walkRight ? 1 : 0, left, left && f.parkLeft ? 1 : 0, f.walkLeft ? 1 : 0];
	}
	function driveComboIndex(lanes) { return DRIVE_COMBOS.findIndex((c) => c.right === lanes[0] && c.left === lanes[3]); }
	// 这组车道合不合法(界面和测试用)：至少一侧有车行道、各项在范围内、有停车道的一侧必须有车行道。
	function lanesValid(lanes) {
		if (!Array.isArray(lanes) || lanes.length !== 6) return false;
		if (!(lanes[0] > 0 || lanes[3] > 0)) return false;
		for (const s of [0, 3]) {
			if (lanes[s] < 0 || lanes[s] > 3 || (lanes[s + 1] !== 0 && lanes[s + 1] !== 1) || (lanes[s + 2] !== 0 && lanes[s + 2] !== 1)) return false;
			if (lanes[s + 1] === 1 && lanes[s] === 0) return false;
		}
		return true;
	}
	// 一句话描述(列表/提示用)："双向4车道(左2右2) 停车:右 人行道:两侧"
	function lanesText(lanes) {
		const f = laneFlags(lanes), i = driveComboIndex(lanes);
		const side = (r, l) => (r && l ? '两侧' : r ? '右' : l ? '左' : '无');
		return `${i >= 0 ? DRIVE_COMBOS[i].name : '自定义'} 停车:${side(f.parkRight, f.parkLeft)} 人行道:${side(f.walkRight, f.walkLeft)}`;
	}

	ME.DRIVE_COMBOS = DRIVE_COMBOS;
	ME.laneFlags = laneFlags;
	ME.lanesFromFlags = lanesFromFlags;
	ME.driveComboIndex = driveComboIndex;
	ME.lanesValid = lanesValid;
	ME.lanesText = lanesText;
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
