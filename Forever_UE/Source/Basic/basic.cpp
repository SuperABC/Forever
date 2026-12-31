#include "map/terrain_factory.h"
#include "common/mod.h"
#include "map/roadnet_factory.h"
#include "map/zone_factory.h"
#include "map/green_factory.h"
#include "map/building_factory.h"
#include "map/component_factory.h"
#include "map/room_factory.h"
#include "populace/name_factory.h"
#include "populace/scheduler_factory.h"
#include "society/job_factory.h"
#include "society/organization_factory.h"
#include "story/script_factory.h"
#include "industry/product_factory.h"
#include "industry/storage_factory.h"
#include "industry/manufacture_factory.h"
#include "traffic/route_factory.h"
#include "traffic/station_factory.h"
#include "traffic/vehicle_factory.h"
#include "player/asset_factory.h"
#include "player/app_factory.h"
#include "player/puzzle_factory.h"
#include "player/weapon_factory.h"

#include "map/terrain_mountain.h"
#include "map/terrain_ocean.h"
#include "map/terrain_beach.h"
#include "map/terrain_river.h"
#include "map/terrain_file.h"
#include "map/roadnet_file.h"
#include "map/roadnet_jing.h"
#include "map/roadnet_checkboard.h"
#include "map/zone_residence.h"
#include "map/building_airport.h"
#include "map/building_port.h"
#include "map/building_commerce_high.h"
#include "map/building_commerce_low.h"
#include "map/building_commerce_middle.h"
#include "map/building_farm.h"
#include "map/building_ranch.h"
#include "map/building_storage_solid.h"
#include "map/building_burger_factory.h"
#include "map/building_office_high.h"
#include "map/building_office_low.h"
#include "map/building_office_middle.h"
#include "map/green_park.h"
#include "map/building_residence_high.h"
#include "map/building_residence_low.h"
#include "map/building_residence_middle.h"
#include "map/building_train_station.h"
#include "map/component_airport.h"
#include "map/component_port.h"
#include "map/component_farm.h"
#include "map/component_ranch.h"
#include "map/component_burger_factory.h"
#include "map/component_storage.h"
#include "map/component_office.h"
#include "map/component_residence.h"
#include "map/component_restaurant.h"
#include "map/component_shop.h"
#include "map/component_stall.h"
#include "map/component_train_station.h"
#include "map/room_airport.h"
#include "map/room_farm.h"
#include "map/room_burger_factory.h"
#include "map/room_office.h"
#include "map/room_parking.h"
#include "map/room_ranch.h"
#include "map/room_flat.h"
#include "map/room_restaurant.h"
#include "map/room_shop.h"
#include "map/room_market.h"
#include "map/room_stall.h"
#include "map/room_train_station.h"
#include "map/room_warehouse.h"
#include "map/room_storage_solid.h"
#include "populace/name_chinese.h"
#include "populace/scheduler_basic.h"
#include "society/job_farm_worker.h"
#include "society/job_ranch_worker.h"
#include "society/job_burger_worker.h"
#include "society/job_restaurant_waiter.h"
#include "society/job_shop_saler.h"
#include "society/job_stall_keeper.h"
#include "society/job_video_maker.h"
#include "society/job_warehouse_keeper.h"
#include "society/organization_farm.h"
#include "society/organization_ranch.h"
#include "society/organization_burger_factory.h"
#include "society/organization_storage.h"
#include "society/organization_restaurant.h"
#include "society/organization_stall.h"
#include "society/organization_shop.h"
#include "society/organization_video_company.h"
#include "story/script_basic.h"
#include "industry/product_beef.h"
#include "industry/product_burger.h"
#include "industry/product_wheat.h"
#include "industry/storage_restaurant.h"
#include "industry/storage_stall.h"
#include "industry/storage_shop.h"
#include "industry/storage_solid.h"
#include "industry/manufacture_farm.h"
#include "industry/manufacture_burger.h"
#include "industry/manufacture_ranch.h"
#include "traffic/route_air.h"
#include "traffic/route_bus.h"
#include "traffic/route_train.h"
#include "traffic/station_air.h"
#include "traffic/station_bus.h"
#include "traffic/station_train.h"
#include "traffic/vehicle_sedan.h"
#include "traffic/vehicle_supercar.h"
#include "traffic/vehicle_fastback.h"
#include "traffic/vehicle_offroad.h"
#include "traffic/vehicle_bug.h"
#include "traffic/vehicle_bus.h"
#include "traffic/vehicle_plane.h"
#include "traffic/vehicle_boat.h"
#include "traffic/vehicle_speedboat.h"
#include "traffic/vehicle_train.h"
#include "traffic/vehicle_truck_box.h"
#include "traffic/vehicle_truck_flatbed.h"
#include "traffic/vehicle_truck_dump.h"
#include "traffic/vehicle_truck_tanker.h"
#include "traffic/vehicle_truck_reefer.h"
#include "player/asset_ammo_pistol.h"
#include "player/asset_ammo_rifle.h"
#include "player/asset_ammo_shotgun.h"
#include "player/asset_ammo_sniper.h"
#include "player/asset_beef.h"
#include "player/asset_burger.h"
#include "player/asset_camera.h"
#include "player/asset_container.h"
#include "player/asset_grenade.h"
#include "player/asset_pistol.h"
#include "player/asset_rifle.h"
#include "player/asset_shotgun.h"
#include "player/asset_smoke_grenade.h"
#include "player/asset_sniper.h"
#include "player/asset_wheat.h"
#include "player/app_bounce.h"
#include "player/app_notes.h"
#include "player/app_music.h"
#include "player/puzzle_tetris.h"
#include "player/puzzle_anykey.h"
#include "player/puzzle_poker.h"
#include "player/puzzle_burger.h"
#include "player/puzzle_miner.h"
#include "player/puzzle_tower.h"
#include "player/puzzle_chase.h"
#include "player/puzzle_rhythm.h"
#include "player/puzzle_tubes.h"
#include "player/puzzle_coins.h"
#include "player/puzzle_dance.h"
#include "player/puzzle_dodge.h"
#include "player/weapon_camera.h"
#include "player/weapon_pistol.h"
#include "player/weapon_rifle.h"
#include "player/weapon_shotgun.h"
#include "player/weapon_sniper.h"
#include "map/room_meeting.h"
#include "map/room_balcony.h"
#include "map/room_villa.h"
#include "map/component_meeting.h"
#include "polit/party_factory.h"
#include "polit/party_republican.h"
#include "polit/party_democratic.h"
#include "society/service_factory.h"
#include "society/service_food.h"
#include "society/service_video.h"
#include "map/component_market.h"
#include "society/organization_market.h"
#include "society/job_market_saler.h"
#include "map/room_barber.h"
#include "map/room_terrace.h"
#include "map/room_roof.h"
#include "map/room_port.h"
#include "map/room_port_hall.h"
#include "map/room_airport_office.h"
#include "map/room_baggage.h"
#include "map/room_arrival.h"
#include "map/room_checkin.h"
#include "map/room_security.h"
#include "map/room_ticket_hall.h"
#include "map/room_station_lobby.h"
#include "map/component_barber.h"
#include "society/organization_barber.h"
#include "society/job_barber.h"
#include "society/service_haircut.h"
#include "map/room_beauty.h"
#include "map/component_beauty.h"
#include "society/organization_beauty.h"
#include "society/job_beautician.h"
#include "society/service_beauty.h"
#include "map/room_photo.h"
#include "map/component_photo.h"
#include "society/organization_photo.h"
#include "society/job_photographer.h"
#include "society/service_photo.h"
#include "map/room_phone.h"
#include "map/component_phone.h"
#include "society/organization_phone.h"
#include "society/job_phone_repairer.h"
#include "society/service_phone.h"
#include "map/room_massage.h"
#include "map/component_massage.h"
#include "society/organization_massage.h"
#include "society/job_masseur.h"
#include "society/service_massage.h"
#include "map/room_bookstore.h"
#include "map/component_bookstore.h"
#include "society/organization_bookstore.h"
#include "society/job_bookseller.h"
#include "society/service_book.h"
#include "map/room_clothing_cheap.h"
#include "map/room_clothing_luxury.h"
#include "map/component_clothing_cheap.h"
#include "map/component_clothing_luxury.h"
#include "society/organization_clothing_cheap.h"
#include "society/organization_clothing_luxury.h"
#include "society/job_clothing_cheap_saler.h"
#include "society/job_clothing_luxury_saler.h"
#include "society/service_clothing.h"
#include "industry/product_book.h"
#include "industry/storage_bookstore.h"
#include "player/asset_book.h"
#include "player/asset_bed_fixture.h"
#include "industry/product_clothes_cheap.h"
#include "industry/product_clothes_luxury.h"
#include "industry/storage_clothing_cheap.h"
#include "industry/storage_clothing_luxury.h"
#include "player/asset_clothes_cheap.h"
#include "player/asset_clothes_luxury.h"

#pragma comment(lib, "Dependence.lib")


using namespace std;

// 每个mod id声明的存在依赖/消费依赖，判定标准见basic.md"依赖"。
// 把宿主的随机host和debugf输出函数绑进本DLL自己那份Dependence，见Dependence/common/mod.md
FOREVER_MOD_BIND_HOST

// 存在依赖：缺了它，这个mod即使生成出来也是坏的(空楼、空园区、没有岗位的组织、有轨道没车的线路、用不了的武器资产……)。
extern "C" __declspec(dllexport) void* GetModDependencies() {
	// Forever_Mod/Empty里的占位mod，见basic.md。
	static const string kRoomEmpty = "room_empty";
	static const string kComponentEmpty = "component_empty";

	static vector<pair<string, vector<string>>> dependencies = {
		{ ResidenceZone::GetId(), { ResidenceMiddleBuilding::GetId() } }, // 内部建筑(中密度side/nshape，园区没有车行道)，缺了只剩一圈空围墙

		// 按tag分配的房间(2026-12-09)：抽到的房间不算依赖，只依赖每个tag的退化房间(flat→room_flat、shop→room_shop、restaurant→room_restaurant、
		// stall→room_stall、office→room_office)；不给component时用的是房间自带的component，由房间自己声明依赖。
		{ ResidenceHighBuilding::GetId(), { ResidenceComponent::GetId(), MeetingComponent::GetId(), FlatRoom::GetId(), RestaurantRoom::GetId(), MeetingRoom::GetId(), ParkingRoom::GetId(), BalconyRoom::GetId(), RoofRoom::GetId(), kComponentEmpty } }, // flat/restaurant tag；地下室停车库；twin的1/2楼single是党派会议室；array的4~7号single是阳台
		{ ResidenceMiddleBuilding::GetId(), { ResidenceComponent::GetId(), FlatRoom::GetId(), RoofRoom::GetId(), kComponentEmpty } }, // side/nshape，屋顶一间设备房(挂占位component)
		{ ResidenceLowBuilding::GetId(), { ResidenceComponent::GetId(), VillaRoom::GetId(), kRoomEmpty } }, // 八套别墅选一套，客厅是room_villa(住人)，其余房间(含车库)是空房
		{ CommerceHighBuilding::GetId(), { ShopRoom::GetId(), RestaurantRoom::GetId(), ParkingRoom::GetId(), kComponentEmpty, RoofRoom::GetId() } }, // 商场(shop/restaurant tag，B1餐厅；地下停车挂占位component)；放不下商场时的双内街小楼也只用商店和餐厅
		{ CommerceMiddleBuilding::GetId(), { ShopRoom::GetId(), RestaurantRoom::GetId(), RoofRoom::GetId(), TerraceRoom::GetId(), kComponentEmpty } }, // 双内街/退台/错位叠盒(shop/restaurant tag)，顶层餐厅
		{ CommerceLowBuilding::GetId(), { MarketComponent::GetId(), MarketRoom::GetId(), WarehouseRoom::GetId(), ParkingRoom::GetId(), StallRoom::GetId() } }, // 超市(room_market+仓库+地下停车，整栋一个component_shop)/路边摊(stall tag)
		{ FarmBuilding::GetId(), { FarmComponent::GetId(), FarmRoom::GetId() } },
		{ RanchBuilding::GetId(), { RanchComponent::GetId(), RanchRoom::GetId() } },
		{ StorageSolidBuilding::GetId(), { StorageComponent::GetId(), SolidStorageRoom::GetId(), kRoomEmpty } }, // 固体仓库：一排库房+装卸场货车车位挂在没墙的空房上(2026-12-08)
		{ BurgerFactoryBuilding::GetId(), { BurgerFactoryComponent::GetId(), BurgerFactoryRoom::GetId(), ParkingRoom::GetId() } }, // 汉堡厂：地下车库+地上一层车间
		{ OfficeLowBuilding::GetId(), { OfficeComponent::GetId(), OfficeRoom::GetId(), ParkingRoom::GetId(), kRoomEmpty, TerraceRoom::GetId(), kComponentEmpty } }, // 地下室停车库；两个门厅是空房；屋顶是露台
		{ OfficeHighBuilding::GetId(), { OfficeComponent::GetId(), OfficeRoom::GetId(), ParkingRoom::GetId(), RoofRoom::GetId(), kComponentEmpty } }, // L型/底座塔楼，地下停车库(2026-12-08)
		{ OfficeMiddleBuilding::GetId(), { OfficeComponent::GetId(), OfficeRoom::GetId(), ParkingRoom::GetId(), RoofRoom::GetId(), kComponentEmpty } }, // 通用T型楼，放得下就带地下停车场(2026-12-08)
		{ TrainStationBuilding::GetId(), { TrainStationComponent::GetId(), TrainStationRoom::GetId(), StationLobbyRoom::GetId(), TicketHallRoom::GetId(), SecurityRoom::GetId(), MarketComponent::GetId(), MarketRoom::GetId(), WarehouseRoom::GetId() } }, // 候车厅、大堂、售票厅、安检、东翼超市(带后仓)
		{ AirportBuilding::GetId(), { AirportComponent::GetId(), AirportRoom::GetId(), CheckinRoom::GetId(), SecurityRoom::GetId(), ArrivalRoom::GetId(), BaggageRoom::GetId(), AirportOfficeRoom::GetId(), kRoomEmpty } }, // 候机厅、值机、安检、出站口、行李提取、员工办公室；停机库和过渡区是空房
		{ PortBuilding::GetId(), { PortComponent::GetId(), PortRoom::GetId(), PortHallRoom::GetId(), TicketHallRoom::GetId(), MarketComponent::GetId(), MarketRoom::GetId(), WarehouseRoom::GetId() } }, // 候船厅、主厅、售票厅、超市(带后仓)，船位见building_port.cpp


		// 带tag的房间：被建筑按tag抽中、建筑又没给component时，用房间自己声明的component，缺了就建不出来。
		{ ShopRoom::GetId(), { ShopComponent::GetId() } },
		{ BarberRoom::GetId(), { BarberComponent::GetId() } }, // shop tag(2026-12-11)
		{ BeautyRoom::GetId(), { BeautyComponent::GetId() } }, // shop tag(2026-12-11)
		{ PhotoRoom::GetId(), { PhotoComponent::GetId() } }, // shop tag(2026-12-11)
		{ PhoneRoom::GetId(), { PhoneComponent::GetId() } }, // shop tag(2026-12-11)
		{ MassageRoom::GetId(), { MassageComponent::GetId() } }, // shop tag(2026-12-11)
		{ BookstoreRoom::GetId(), { BookstoreComponent::GetId() } }, // shop tag(2026-12-11)
		{ CheapClothingRoom::GetId(), { CheapClothingComponent::GetId() } }, // shop tag(2026-12-11)
		{ LuxuryClothingRoom::GetId(), { LuxuryClothingComponent::GetId() } }, // shop tag(2026-12-12)
		{ RestaurantRoom::GetId(), { RestaurantComponent::GetId() } },
		{ StallRoom::GetId(), { StallComponent::GetId() } },

		// 组织按岗位id生成岗位，缺了岗位就是一个没人上班的空壳组织。
		{ ShopOrganization::GetId(), { ShopSalerJob::GetId() } },
		{ MarketOrganization::GetId(), { MarketSalerJob::GetId(), WarehouseKeeperJob::GetId() } },
		{ BarberOrganization::GetId(), { BarberJob::GetId() } },
		{ BeautyOrganization::GetId(), { BeauticianJob::GetId() } },
		{ PhotoOrganization::GetId(), { PhotographerJob::GetId() } },
		{ PhoneOrganization::GetId(), { PhoneRepairerJob::GetId() } },
		{ MassageOrganization::GetId(), { MasseurJob::GetId() } },
		{ BookstoreOrganization::GetId(), { BooksellerJob::GetId() } },
		{ CheapClothingOrganization::GetId(), { CheapClothingSalerJob::GetId() } },
		{ LuxuryClothingOrganization::GetId(), { LuxuryClothingSalerJob::GetId() } },
		{ RestaurantOrganization::GetId(), { RestaurantWaiterJob::GetId() } },
		{ StallOrganization::GetId(), { StallKeeperJob::GetId() } },
		{ VideoCompanyOrganization::GetId(), { VideoMakerJob::GetId() } },
		{ FarmOrganization::GetId(), { FarmWorkerJob::GetId() } },
		{ RanchOrganization::GetId(), { RanchWorkerJob::GetId() } },
		{ BurgerFactoryOrganization::GetId(), { BurgerWorkerJob::GetId() } },
		{ StorageOrganization::GetId(), { WarehouseKeeperJob::GetId() } },

		// 工坊产出的产品，缺了产能为0、什么都不生产。
		{ FarmManufacture::GetId(), { WheatProduct::GetId() } },
		{ RanchManufacture::GetId(), { BeefProduct::GetId() } },
		{ BurgerManufacture::GetId(), { BurgerProduct::GetId() } },

		// 线路按vehicleType(id)生成车辆，缺了轨道照修(可能拆楼)、一辆车都没有。
		{ BusRoute::GetId(), { BusVehicle::GetId() } },
		{ TrainRoute::GetId(), { TrainVehicle::GetId() } },
		{ AirRoute::GetId(), { PlaneVehicle::GetId() } },

		{ PistolWeapon::GetId(), { PistolAmmoAsset::GetId() } }, // 换弹消耗的备弹，缺了打完一匣就没法换弹
		{ RifleWeapon::GetId(), { RifleAmmoAsset::GetId() } },
		{ ShotgunWeapon::GetId(), { ShotgunAmmoAsset::GetId() } },
		{ SniperWeapon::GetId(), { SniperAmmoAsset::GetId() } },
		{ PistolWeaponAsset::GetId(), { PistolWeapon::GetId() } }, // 在肩膀上激活时装备的武器(AssetMod::weaponType)，缺了这件资产用不了
		{ RifleWeaponAsset::GetId(), { RifleWeapon::GetId() } },
		{ ShotgunWeaponAsset::GetId(), { ShotgunWeapon::GetId() } },
		{ SniperWeaponAsset::GetId(), { SniperWeapon::GetId() } },
		{ CameraWeaponAsset::GetId(), { CameraWeapon::GetId() } }, // 相机不用弹药，没有对应的弹药资产依赖
	};
	return (void*)&dependencies;
}

// 消费依赖：缺了它，这个mod只是不会生成/少一种来源/少点东西，游戏照常运行；配置界面只标黄提示。
extern "C" __declspec(dllexport) void* GetModConsumptions() {
	static vector<pair<string, vector<string>>> consumptions = {
		{ RiverTerrain::GetId(), { MountainTerrain::GetId() } }, // 河只从山体格子流出来，没有山就没有河

		// 组织只挑"要求的组件都有"的楼来成立，组件/房间缺了这个组织就不会出现。
		{ ShopOrganization::GetId(), { ShopComponent::GetId(), ShopRoom::GetId() } },
		{ MarketOrganization::GetId(), { MarketComponent::GetId(), MarketRoom::GetId(), WarehouseRoom::GetId() } },
		{ BarberOrganization::GetId(), { BarberComponent::GetId(), BarberRoom::GetId() } },
		{ BeautyOrganization::GetId(), { BeautyComponent::GetId(), BeautyRoom::GetId() } },
		{ PhotoOrganization::GetId(), { PhotoComponent::GetId(), PhotoRoom::GetId() } },
		{ PhoneOrganization::GetId(), { PhoneComponent::GetId(), PhoneRoom::GetId() } },
		{ MassageOrganization::GetId(), { MassageComponent::GetId(), MassageRoom::GetId() } },
		{ BookstoreOrganization::GetId(), { BookstoreComponent::GetId(), BookstoreRoom::GetId() } },
		{ CheapClothingOrganization::GetId(), { CheapClothingComponent::GetId(), CheapClothingRoom::GetId() } },
		{ LuxuryClothingOrganization::GetId(), { LuxuryClothingComponent::GetId(), LuxuryClothingRoom::GetId() } },
		{ RestaurantOrganization::GetId(), { RestaurantComponent::GetId(), RestaurantRoom::GetId() } },
		{ StallOrganization::GetId(), { StallComponent::GetId(), StallRoom::GetId() } },
		{ VideoCompanyOrganization::GetId(), { OfficeComponent::GetId(), OfficeRoom::GetId() } },
		{ FarmOrganization::GetId(), { FarmComponent::GetId(), FarmRoom::GetId() } },
		{ RanchOrganization::GetId(), { RanchComponent::GetId(), RanchRoom::GetId() } },
		{ BurgerFactoryOrganization::GetId(), { BurgerFactoryComponent::GetId(), BurgerFactoryRoom::GetId() } },
		{ StorageOrganization::GetId(), { StorageComponent::GetId(), SolidStorageRoom::GetId() } },

		// 工坊/仓库只从房间的manufactureTypes/storageType生成，同一种工坊可以开在几种房间里，没有房间就不会出现。
		// 房间不反过来依赖它们(缺了只是少条产线/少个仓库)。
		{ FarmManufacture::GetId(), { FarmRoom::GetId() } },
		{ RanchManufacture::GetId(), { RanchRoom::GetId() } },
		{ BurgerManufacture::GetId(), { BurgerFactoryRoom::GetId() } },
		{ ShopStorage::GetId(), { WarehouseRoom::GetId() } }, // storageType="storage_shop"
		{ RestaurantStorage::GetId(), { RestaurantRoom::GetId() } }, // storageType="storage_restaurant"
		{ StallStorage::GetId(), { StallRoom::GetId() } }, // storageType="storage_stall"
		{ BookstoreStorage::GetId(), { BookstoreRoom::GetId() } }, // storageType="storage_bookstore"
		{ CheapClothingStorage::GetId(), { CheapClothingRoom::GetId() } }, // storageType="storage_clothing_cheap"
		{ LuxuryClothingStorage::GetId(), { LuxuryClothingRoom::GetId() } }, // storageType="storage_clothing_luxury"
		{ SolidStorage::GetId(), { SolidStorageRoom::GetId() } }, // storageType="storage_solid"

		// 配方原料：缺了照样生产汉堡，原料按缺口外购。
		{ BurgerProduct::GetId(), { WheatProduct::GetId(), BeefProduct::GetId() } },
		// 仓库和产品靠分类标签(categories)匹配，缺了这类货就不会流进来。
		{ SolidStorage::GetId(), { WheatProduct::GetId(), BeefProduct::GetId(), BurgerProduct::GetId() } }, // 收带solid标签的货

		// 线路按stationType匹配站点，一个站都匹配不到这条线路就不生成。
		{ BusRoute::GetId(), { BusStation::GetId() } },
		{ TrainRoute::GetId(), { TrainStation::GetId() } },
		{ AirRoute::GetId(), { AirStation::GetId() } },
		// 楼里的站点只从带stationMod的楼生成(Traffic::InitStations)，没有楼就不会出现站点。公交站是路边站，不消费楼。
		{ TrainStation::GetId(), { TrainStationBuilding::GetId() } },
		{ AirStation::GetId(), { AirportBuilding::GetId() } },

		{ BurgerAsset::GetId(), { BurgerProduct::GetId() } }, // productType：商店零售价，缺了商店里就不卖它
		{ BookAsset::GetId(), { BookProduct::GetId() } }, // productType：商店零售价，缺了商店里就不卖它
		{ CheapClothesAsset::GetId(), { CheapClothesProduct::GetId() } }, // productType：商店零售价，缺了商店里就不卖它
		{ LuxuryClothesAsset::GetId(), { LuxuryClothesProduct::GetId() } }, // productType：商店零售价，缺了商店里就不卖它
	};
	return (void*)&consumptions;
}

extern "C" __declspec(dllexport) void* GetModTerrains() {
	static vector<string> mods = { OceanTerrain::GetId(), MountainTerrain::GetId(), RiverTerrain::GetId(), FileTerrain::GetId(), BeachTerrain::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModTerrains(TerrainFactory* factory) {
	factory->RegisterTerrain(OceanTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new OceanTerrain(args); },
		[](TerrainMod* m) { delete m; });
	factory->RegisterTerrain(MountainTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new MountainTerrain(args); },
		[](TerrainMod* m) { delete m; });
	factory->RegisterTerrain(RiverTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new RiverTerrain(args); },
		[](TerrainMod* m) { delete m; });
	factory->RegisterTerrain(BeachTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new BeachTerrain(args); },
		[](TerrainMod* m) { delete m; });
	factory->RegisterTerrain(FileTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new FileTerrain(args); },
		[](TerrainMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModTerrains(TerrainFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModRoadnets() {
	static vector<string> mods = { JingRoadnet::GetId(), CheckboardRoadnet::GetId(), FileRoadnet::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModRoadnets(RoadnetFactory* factory) {
	factory->RegisterRoadnet(JingRoadnet::GetId(),
		[](const std::string& args) -> RoadnetMod* { return new JingRoadnet(args); },
		[](RoadnetMod* m) { delete m; });
	factory->RegisterRoadnet(CheckboardRoadnet::GetId(),
		[](const std::string& args) -> RoadnetMod* { return new CheckboardRoadnet(args); },
		[](RoadnetMod* m) { delete m; });
	factory->RegisterRoadnet(FileRoadnet::GetId(),
		[](const std::string& args) -> RoadnetMod* { return new FileRoadnet(args); },
		[](RoadnetMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModRoadnets(RoadnetFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModZones() {
	static vector<string> mods = { ResidenceZone::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModZones(ZoneFactory* factory) {
	factory->RegisterZone(ResidenceZone::GetId(),
		[](const std::string&) -> ZoneMod* { return new ResidenceZone(); },
		[](ZoneMod* m) { delete m; },
		&ResidenceZone::Assign);
}
extern "C" __declspec(dllexport) void FinishModZones(ZoneFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModGreens() {
	static vector<string> mods = { ParkGreen::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModGreens(GreenFactory* factory) {
	factory->RegisterGreen(ParkGreen::GetId(),
		[](const std::string&) -> GreenMod* { return new ParkGreen(); },
		[](GreenMod* m) { delete m; },
		&ParkGreen::GetPowerFree, &ParkGreen::GetPowerLinked);
}
extern "C" __declspec(dllexport) void FinishModGreens(GreenFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModParties() {
	static vector<string> mods = { RepublicanParty::GetId(), DemocraticParty::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModParties(PartyFactory* factory) {
	factory->RegisterParty(RepublicanParty::GetId(),
		[](const std::string&) -> PartyMod* { return new RepublicanParty(); },
		[](PartyMod* m) { delete m; });
	factory->RegisterParty(DemocraticParty::GetId(),
		[](const std::string&) -> PartyMod* { return new DemocraticParty(); },
		[](PartyMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModParties(PartyFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModServices() {
	static vector<string> mods = { FoodService::GetId(), VideoService::GetId(), HaircutService::GetId(), BeautyService::GetId(), PhotoService::GetId(), PhoneService::GetId(), MassageService::GetId(), BookService::GetId(), ClothingService::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModServices(ServiceFactory* factory) {
	factory->RegisterService(FoodService::GetId(),
		[](const std::string&) -> ServiceMod* { return new FoodService(); },
		[](ServiceMod* m) { delete m; },
		&FoodService::GetCategory, &FoodService::GetPower);
	factory->RegisterService(VideoService::GetId(),
		[](const std::string&) -> ServiceMod* { return new VideoService(); },
		[](ServiceMod* m) { delete m; },
		&VideoService::GetCategory, &VideoService::GetPower);
	factory->RegisterService(HaircutService::GetId(),
		[](const std::string&) -> ServiceMod* { return new HaircutService(); },
		[](ServiceMod* m) { delete m; },
		&HaircutService::GetCategory, &HaircutService::GetPower);
	factory->RegisterService(BeautyService::GetId(),
		[](const std::string&) -> ServiceMod* { return new BeautyService(); },
		[](ServiceMod* m) { delete m; },
		&BeautyService::GetCategory, &BeautyService::GetPower);
	factory->RegisterService(PhotoService::GetId(),
		[](const std::string&) -> ServiceMod* { return new PhotoService(); },
		[](ServiceMod* m) { delete m; },
		&PhotoService::GetCategory, &PhotoService::GetPower);
	factory->RegisterService(PhoneService::GetId(),
		[](const std::string&) -> ServiceMod* { return new PhoneService(); },
		[](ServiceMod* m) { delete m; },
		&PhoneService::GetCategory, &PhoneService::GetPower);
	factory->RegisterService(MassageService::GetId(),
		[](const std::string&) -> ServiceMod* { return new MassageService(); },
		[](ServiceMod* m) { delete m; },
		&MassageService::GetCategory, &MassageService::GetPower);
	factory->RegisterService(BookService::GetId(),
		[](const std::string&) -> ServiceMod* { return new BookService(); },
		[](ServiceMod* m) { delete m; },
		&BookService::GetCategory, &BookService::GetPower);
	factory->RegisterService(ClothingService::GetId(),
		[](const std::string&) -> ServiceMod* { return new ClothingService(); },
		[](ServiceMod* m) { delete m; },
		&ClothingService::GetCategory, &ClothingService::GetPower);
}
extern "C" __declspec(dllexport) void FinishModServices(ServiceFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModBuildings() {
	static vector<string> mods = {
		ResidenceHighBuilding::GetId(), ResidenceMiddleBuilding::GetId(), ResidenceLowBuilding::GetId(),
		CommerceHighBuilding::GetId(), CommerceMiddleBuilding::GetId(), CommerceLowBuilding::GetId(),
		FarmBuilding::GetId(), RanchBuilding::GetId(), StorageSolidBuilding::GetId(), BurgerFactoryBuilding::GetId(),
		OfficeHighBuilding::GetId(), OfficeMiddleBuilding::GetId(), OfficeLowBuilding::GetId(),
		TrainStationBuilding::GetId(), AirportBuilding::GetId(), PortBuilding::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModBuildings(BuildingFactory* factory) {
	factory->RegisterBuilding(ResidenceHighBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new ResidenceHighBuilding(); },
		[](BuildingMod* m) { delete m; },
		&ResidenceHighBuilding::RandomAcreage, &ResidenceHighBuilding::GetAcreageMin, &ResidenceHighBuilding::GetAcreageMax,
		&ResidenceHighBuilding::GetPower, &ResidenceHighBuilding::Assign);
	factory->RegisterBuilding(ResidenceMiddleBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new ResidenceMiddleBuilding(); },
		[](BuildingMod* m) { delete m; },
		&ResidenceMiddleBuilding::RandomAcreage, &ResidenceMiddleBuilding::GetAcreageMin, &ResidenceMiddleBuilding::GetAcreageMax,
		&ResidenceMiddleBuilding::GetPower, &ResidenceMiddleBuilding::Assign);
	factory->RegisterBuilding(ResidenceLowBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new ResidenceLowBuilding(); },
		[](BuildingMod* m) { delete m; },
		&ResidenceLowBuilding::RandomAcreage, &ResidenceLowBuilding::GetAcreageMin, &ResidenceLowBuilding::GetAcreageMax,
		&ResidenceLowBuilding::GetPower, &ResidenceLowBuilding::Assign);
	factory->RegisterBuilding(CommerceHighBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new CommerceHighBuilding(); },
		[](BuildingMod* m) { delete m; },
		&CommerceHighBuilding::RandomAcreage, &CommerceHighBuilding::GetAcreageMin, &CommerceHighBuilding::GetAcreageMax,
		&CommerceHighBuilding::GetPower, &CommerceHighBuilding::Assign);
	factory->RegisterBuilding(CommerceMiddleBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new CommerceMiddleBuilding(); },
		[](BuildingMod* m) { delete m; },
		&CommerceMiddleBuilding::RandomAcreage, &CommerceMiddleBuilding::GetAcreageMin, &CommerceMiddleBuilding::GetAcreageMax,
		&CommerceMiddleBuilding::GetPower, &CommerceMiddleBuilding::Assign);
	factory->RegisterBuilding(CommerceLowBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new CommerceLowBuilding(); },
		[](BuildingMod* m) { delete m; },
		&CommerceLowBuilding::RandomAcreage, &CommerceLowBuilding::GetAcreageMin, &CommerceLowBuilding::GetAcreageMax,
		&CommerceLowBuilding::GetPower, &CommerceLowBuilding::Assign);
	factory->RegisterBuilding(FarmBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new FarmBuilding(); },
		[](BuildingMod* m) { delete m; },
		&FarmBuilding::RandomAcreage, &FarmBuilding::GetAcreageMin, &FarmBuilding::GetAcreageMax,
		&FarmBuilding::GetPower, &FarmBuilding::Assign);
	factory->RegisterBuilding(RanchBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new RanchBuilding(); },
		[](BuildingMod* m) { delete m; },
		&RanchBuilding::RandomAcreage, &RanchBuilding::GetAcreageMin, &RanchBuilding::GetAcreageMax,
		&RanchBuilding::GetPower, &RanchBuilding::Assign);
	factory->RegisterBuilding(StorageSolidBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new StorageSolidBuilding(); },
		[](BuildingMod* m) { delete m; },
		&StorageSolidBuilding::RandomAcreage, &StorageSolidBuilding::GetAcreageMin, &StorageSolidBuilding::GetAcreageMax,
		&StorageSolidBuilding::GetPower, &StorageSolidBuilding::Assign);
	factory->RegisterBuilding(BurgerFactoryBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new BurgerFactoryBuilding(); },
		[](BuildingMod* m) { delete m; },
		&BurgerFactoryBuilding::RandomAcreage, &BurgerFactoryBuilding::GetAcreageMin, &BurgerFactoryBuilding::GetAcreageMax,
		&BurgerFactoryBuilding::GetPower, &BurgerFactoryBuilding::Assign);
	factory->RegisterBuilding(OfficeHighBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new OfficeHighBuilding(); },
		[](BuildingMod* m) { delete m; },
		&OfficeHighBuilding::RandomAcreage, &OfficeHighBuilding::GetAcreageMin, &OfficeHighBuilding::GetAcreageMax,
		&OfficeHighBuilding::GetPower, &OfficeHighBuilding::Assign);
	factory->RegisterBuilding(OfficeMiddleBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new OfficeMiddleBuilding(); },
		[](BuildingMod* m) { delete m; },
		&OfficeMiddleBuilding::RandomAcreage, &OfficeMiddleBuilding::GetAcreageMin, &OfficeMiddleBuilding::GetAcreageMax,
		&OfficeMiddleBuilding::GetPower, &OfficeMiddleBuilding::Assign);
	factory->RegisterBuilding(OfficeLowBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new OfficeLowBuilding(); },
		[](BuildingMod* m) { delete m; },
		&OfficeLowBuilding::RandomAcreage, &OfficeLowBuilding::GetAcreageMin, &OfficeLowBuilding::GetAcreageMax,
		&OfficeLowBuilding::GetPower, &OfficeLowBuilding::Assign);
	factory->RegisterBuilding(TrainStationBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new TrainStationBuilding(); },
		[](BuildingMod* m) { delete m; },
		&TrainStationBuilding::RandomAcreage, &TrainStationBuilding::GetAcreageMin, &TrainStationBuilding::GetAcreageMax,
		&TrainStationBuilding::GetPower, &TrainStationBuilding::Assign);
	factory->RegisterBuilding(AirportBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new AirportBuilding(); },
		[](BuildingMod* m) { delete m; },
		&AirportBuilding::RandomAcreage, &AirportBuilding::GetAcreageMin, &AirportBuilding::GetAcreageMax,
		&AirportBuilding::GetPower, &AirportBuilding::Assign);
	factory->RegisterBuilding(PortBuilding::GetId(),
		[](const std::string&) -> BuildingMod* { return new PortBuilding(); },
		[](BuildingMod* m) { delete m; },
		&PortBuilding::RandomAcreage, &PortBuilding::GetAcreageMin, &PortBuilding::GetAcreageMax,
		&PortBuilding::GetPower, &PortBuilding::Assign);
}
extern "C" __declspec(dllexport) void FinishModBuildings(BuildingFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModComponents() {
	static vector<string> mods = { ResidenceComponent::GetId(), ShopComponent::GetId(), RestaurantComponent::GetId(), FarmComponent::GetId(), RanchComponent::GetId(), BurgerFactoryComponent::GetId(), StorageComponent::GetId(), OfficeComponent::GetId(),
		TrainStationComponent::GetId(), AirportComponent::GetId(), PortComponent::GetId(), MeetingComponent::GetId(), StallComponent::GetId(), MarketComponent::GetId(), BarberComponent::GetId(), BeautyComponent::GetId(), PhotoComponent::GetId(), PhoneComponent::GetId(), MassageComponent::GetId(), BookstoreComponent::GetId(), CheapClothingComponent::GetId(), LuxuryClothingComponent::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModComponents(ComponentFactory* factory) {
	factory->RegisterComponent(ResidenceComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new ResidenceComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(ShopComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new ShopComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(RestaurantComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new RestaurantComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(FarmComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new FarmComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(RanchComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new RanchComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(BurgerFactoryComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new BurgerFactoryComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(StorageComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new StorageComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(OfficeComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new OfficeComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(TrainStationComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new TrainStationComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(AirportComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new AirportComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(PortComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new PortComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(MeetingComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new MeetingComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(StallComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new StallComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(MarketComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new MarketComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(BarberComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new BarberComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(BeautyComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new BeautyComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(PhotoComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new PhotoComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(PhoneComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new PhoneComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(MassageComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new MassageComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(BookstoreComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new BookstoreComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(CheapClothingComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new CheapClothingComponent(); },
		[](ComponentMod* m) { delete m; });
	factory->RegisterComponent(LuxuryClothingComponent::GetId(),
		[](const std::string&) -> ComponentMod* { return new LuxuryClothingComponent(); },
		[](ComponentMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModComponents(ComponentFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModRooms() {
	static vector<string> mods = {
		FlatRoom::GetId(), OfficeRoom::GetId(), ShopRoom::GetId(), RestaurantRoom::GetId(), WarehouseRoom::GetId(), SolidStorageRoom::GetId(), ParkingRoom::GetId(),
		FarmRoom::GetId(), RanchRoom::GetId(), BurgerFactoryRoom::GetId(),
		TrainStationRoom::GetId(), AirportRoom::GetId(), MeetingRoom::GetId(), BalconyRoom::GetId(), VillaRoom::GetId(), MarketRoom::GetId(), StallRoom::GetId(), BarberRoom::GetId(), BeautyRoom::GetId(), PhotoRoom::GetId(), PhoneRoom::GetId(), MassageRoom::GetId(), BookstoreRoom::GetId(), CheapClothingRoom::GetId(), LuxuryClothingRoom::GetId(), StationLobbyRoom::GetId(),
		TicketHallRoom::GetId(), SecurityRoom::GetId(), CheckinRoom::GetId(), ArrivalRoom::GetId(), BaggageRoom::GetId(), AirportOfficeRoom::GetId(), PortHallRoom::GetId(), PortRoom::GetId(), RoofRoom::GetId(), TerraceRoom::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModRooms(RoomFactory* factory) {
	factory->RegisterRoom(FlatRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new FlatRoom(); },
		[](RoomMod* m) { delete m; },
		&FlatRoom::GetTags, nullptr);
	factory->RegisterRoom(OfficeRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new OfficeRoom(); },
		[](RoomMod* m) { delete m; },
		&OfficeRoom::GetTags, nullptr);
	factory->RegisterRoom(ShopRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new ShopRoom(); },
		[](RoomMod* m) { delete m; },
		&ShopRoom::GetTags, &ShopRoom::GetComponent);
	factory->RegisterRoom(RestaurantRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new RestaurantRoom(); },
		[](RoomMod* m) { delete m; },
		&RestaurantRoom::GetTags, &RestaurantRoom::GetComponent);
	factory->RegisterRoom(WarehouseRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new WarehouseRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(SolidStorageRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new SolidStorageRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(ParkingRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new ParkingRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(FarmRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new FarmRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(RanchRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new RanchRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(BurgerFactoryRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new BurgerFactoryRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(TrainStationRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new TrainStationRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(AirportRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new AirportRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(MeetingRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new MeetingRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(BalconyRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new BalconyRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(VillaRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new VillaRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(MarketRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new MarketRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(StallRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new StallRoom(); },
		[](RoomMod* m) { delete m; },
		&StallRoom::GetTags, &StallRoom::GetComponent);
	factory->RegisterRoom(StationLobbyRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new StationLobbyRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(TicketHallRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new TicketHallRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(SecurityRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new SecurityRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(CheckinRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new CheckinRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(ArrivalRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new ArrivalRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(BaggageRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new BaggageRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(AirportOfficeRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new AirportOfficeRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(PortHallRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new PortHallRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(PortRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new PortRoom(); },
		[](RoomMod* m) { delete m; });
	factory->RegisterRoom(RoofRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new RoofRoom(); },
		[](RoomMod* m) { delete m; },
		&RoofRoom::GetTags, nullptr);
	factory->RegisterRoom(TerraceRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new TerraceRoom(); },
		[](RoomMod* m) { delete m; },
		&TerraceRoom::GetTags, nullptr);
	factory->RegisterRoom(BarberRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new BarberRoom(); },
		[](RoomMod* m) { delete m; },
		&BarberRoom::GetTags, &BarberRoom::GetComponent);
	factory->RegisterRoom(BeautyRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new BeautyRoom(); },
		[](RoomMod* m) { delete m; },
		&BeautyRoom::GetTags, &BeautyRoom::GetComponent);
	factory->RegisterRoom(PhotoRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new PhotoRoom(); },
		[](RoomMod* m) { delete m; },
		&PhotoRoom::GetTags, &PhotoRoom::GetComponent);
	factory->RegisterRoom(PhoneRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new PhoneRoom(); },
		[](RoomMod* m) { delete m; },
		&PhoneRoom::GetTags, &PhoneRoom::GetComponent);
	factory->RegisterRoom(MassageRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new MassageRoom(); },
		[](RoomMod* m) { delete m; },
		&MassageRoom::GetTags, &MassageRoom::GetComponent);
	factory->RegisterRoom(BookstoreRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new BookstoreRoom(); },
		[](RoomMod* m) { delete m; },
		&BookstoreRoom::GetTags, &BookstoreRoom::GetComponent);
	factory->RegisterRoom(CheapClothingRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new CheapClothingRoom(); },
		[](RoomMod* m) { delete m; },
		&CheapClothingRoom::GetTags, &CheapClothingRoom::GetComponent);
	factory->RegisterRoom(LuxuryClothingRoom::GetId(),
		[](const std::string&) -> RoomMod* { return new LuxuryClothingRoom(); },
		[](RoomMod* m) { delete m; },
		&LuxuryClothingRoom::GetTags, &LuxuryClothingRoom::GetComponent);
}
extern "C" __declspec(dllexport) void FinishModRooms(RoomFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModNames() {
	static vector<string> mods = { ChineseName::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModNames(NameFactory* factory) {
	factory->RegisterName(ChineseName::GetId(),
		[](const std::string&) -> NameMod* { return new ChineseName(); },
		[](NameMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModNames(NameFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModSchedulers() {
	static vector<string> mods = { SchedulerBasic::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModSchedulers(SchedulerFactory* factory) {
	factory->RegisterScheduler(SchedulerBasic::GetId(),
		[](const std::string&) -> SchedulerMod* { return new SchedulerBasic(); },
		[](SchedulerMod* m) { delete m; },
		&SchedulerBasic::GetPower);
}
extern "C" __declspec(dllexport) void FinishModSchedulers(SchedulerFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModJobs() {
	static vector<string> mods = { ShopSalerJob::GetId(), RestaurantWaiterJob::GetId(), StallKeeperJob::GetId(), WarehouseKeeperJob::GetId(), FarmWorkerJob::GetId(), RanchWorkerJob::GetId(), BurgerWorkerJob::GetId(), VideoMakerJob::GetId(), MarketSalerJob::GetId(), BarberJob::GetId(), BeauticianJob::GetId(), PhotographerJob::GetId(), PhoneRepairerJob::GetId(), MasseurJob::GetId(), BooksellerJob::GetId(), CheapClothingSalerJob::GetId(), LuxuryClothingSalerJob::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModJobs(JobFactory* factory) {
	factory->RegisterJob(WarehouseKeeperJob::GetId(),
		[](const std::string&) -> JobMod* { return new WarehouseKeeperJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(FarmWorkerJob::GetId(),
		[](const std::string&) -> JobMod* { return new FarmWorkerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(RanchWorkerJob::GetId(),
		[](const std::string&) -> JobMod* { return new RanchWorkerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(BurgerWorkerJob::GetId(),
		[](const std::string&) -> JobMod* { return new BurgerWorkerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(ShopSalerJob::GetId(),
		[](const std::string&) -> JobMod* { return new ShopSalerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(RestaurantWaiterJob::GetId(),
		[](const std::string&) -> JobMod* { return new RestaurantWaiterJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(StallKeeperJob::GetId(),
		[](const std::string&) -> JobMod* { return new StallKeeperJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(VideoMakerJob::GetId(),
		[](const std::string&) -> JobMod* { return new VideoMakerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(MarketSalerJob::GetId(),
		[](const std::string&) -> JobMod* { return new MarketSalerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(BarberJob::GetId(),
		[](const std::string&) -> JobMod* { return new BarberJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(BeauticianJob::GetId(),
		[](const std::string&) -> JobMod* { return new BeauticianJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(PhotographerJob::GetId(),
		[](const std::string&) -> JobMod* { return new PhotographerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(PhoneRepairerJob::GetId(),
		[](const std::string&) -> JobMod* { return new PhoneRepairerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(MasseurJob::GetId(),
		[](const std::string&) -> JobMod* { return new MasseurJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(BooksellerJob::GetId(),
		[](const std::string&) -> JobMod* { return new BooksellerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(CheapClothingSalerJob::GetId(),
		[](const std::string&) -> JobMod* { return new CheapClothingSalerJob(); },
		[](JobMod* m) { delete m; });
	factory->RegisterJob(LuxuryClothingSalerJob::GetId(),
		[](const std::string&) -> JobMod* { return new LuxuryClothingSalerJob(); },
		[](JobMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModJobs(JobFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModOrganizations() {
	static vector<string> mods = { ShopOrganization::GetId(), RestaurantOrganization::GetId(), StallOrganization::GetId(), FarmOrganization::GetId(), RanchOrganization::GetId(), BurgerFactoryOrganization::GetId(), StorageOrganization::GetId(), VideoCompanyOrganization::GetId(), MarketOrganization::GetId(), BarberOrganization::GetId(), BeautyOrganization::GetId(), PhotoOrganization::GetId(), PhoneOrganization::GetId(), MassageOrganization::GetId(), BookstoreOrganization::GetId(), CheapClothingOrganization::GetId(), LuxuryClothingOrganization::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModOrganizations(OrganizationFactory* factory) {
	factory->RegisterOrganization(FarmOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new FarmOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&FarmOrganization::GetPower, &FarmOrganization::GetRequirements);
	factory->RegisterOrganization(RanchOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new RanchOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&RanchOrganization::GetPower, &RanchOrganization::GetRequirements);
	factory->RegisterOrganization(BurgerFactoryOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new BurgerFactoryOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&BurgerFactoryOrganization::GetPower, &BurgerFactoryOrganization::GetRequirements);
	factory->RegisterOrganization(StorageOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new StorageOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&StorageOrganization::GetPower, &StorageOrganization::GetRequirements);
	factory->RegisterOrganization(ShopOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new ShopOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&ShopOrganization::GetPower, &ShopOrganization::GetRequirements);
	factory->RegisterOrganization(RestaurantOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new RestaurantOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&RestaurantOrganization::GetPower, &RestaurantOrganization::GetRequirements);
	factory->RegisterOrganization(StallOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new StallOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&StallOrganization::GetPower, &StallOrganization::GetRequirements);
	factory->RegisterOrganization(VideoCompanyOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new VideoCompanyOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&VideoCompanyOrganization::GetPower, &VideoCompanyOrganization::GetRequirements);
	factory->RegisterOrganization(MarketOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new MarketOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&MarketOrganization::GetPower, &MarketOrganization::GetRequirements);
	factory->RegisterOrganization(BarberOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new BarberOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&BarberOrganization::GetPower, &BarberOrganization::GetRequirements);
	factory->RegisterOrganization(BeautyOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new BeautyOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&BeautyOrganization::GetPower, &BeautyOrganization::GetRequirements);
	factory->RegisterOrganization(PhotoOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new PhotoOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&PhotoOrganization::GetPower, &PhotoOrganization::GetRequirements);
	factory->RegisterOrganization(PhoneOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new PhoneOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&PhoneOrganization::GetPower, &PhoneOrganization::GetRequirements);
	factory->RegisterOrganization(MassageOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new MassageOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&MassageOrganization::GetPower, &MassageOrganization::GetRequirements);
	factory->RegisterOrganization(BookstoreOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new BookstoreOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&BookstoreOrganization::GetPower, &BookstoreOrganization::GetRequirements);
	factory->RegisterOrganization(CheapClothingOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new CheapClothingOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&CheapClothingOrganization::GetPower, &CheapClothingOrganization::GetRequirements);
	factory->RegisterOrganization(LuxuryClothingOrganization::GetId(),
		[](const std::string&) -> OrganizationMod* { return new LuxuryClothingOrganization(); },
		[](OrganizationMod* m) { delete m; },
		&LuxuryClothingOrganization::GetPower, &LuxuryClothingOrganization::GetRequirements);
}
extern "C" __declspec(dllexport) void FinishModOrganizations(OrganizationFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModScripts() {
	static vector<string> mods = { ScriptBasic::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModScripts(ScriptFactory* factory) {
	factory->RegisterScript(ScriptBasic::GetId(),
		[](const std::string&) -> ScriptMod* { return new ScriptBasic(); },
		[](ScriptMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModScripts(ScriptFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModProducts() {
	static vector<string> mods = { WheatProduct::GetId(), BeefProduct::GetId(), BurgerProduct::GetId(), BookProduct::GetId(), CheapClothesProduct::GetId(), LuxuryClothesProduct::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModProducts(ProductFactory* factory) {
	factory->RegisterProduct(WheatProduct::GetId(),
		[](const std::string&) -> ProductMod* { return new WheatProduct(); },
		[](ProductMod* m) { delete m; });
	factory->RegisterProduct(BeefProduct::GetId(),
		[](const std::string&) -> ProductMod* { return new BeefProduct(); },
		[](ProductMod* m) { delete m; });
	factory->RegisterProduct(BurgerProduct::GetId(),
		[](const std::string&) -> ProductMod* { return new BurgerProduct(); },
		[](ProductMod* m) { delete m; });
	factory->RegisterProduct(BookProduct::GetId(),
		[](const std::string&) -> ProductMod* { return new BookProduct(); },
		[](ProductMod* m) { delete m; });
	factory->RegisterProduct(CheapClothesProduct::GetId(),
		[](const std::string&) -> ProductMod* { return new CheapClothesProduct(); },
		[](ProductMod* m) { delete m; });
	factory->RegisterProduct(LuxuryClothesProduct::GetId(),
		[](const std::string&) -> ProductMod* { return new LuxuryClothesProduct(); },
		[](ProductMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModProducts(ProductFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModStorages() {
	static vector<string> mods = { SolidStorage::GetId(), ShopStorage::GetId(), RestaurantStorage::GetId(), StallStorage::GetId(), BookstoreStorage::GetId(), CheapClothingStorage::GetId(), LuxuryClothingStorage::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModStorages(StorageFactory* factory) {
	factory->RegisterStorage(SolidStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new SolidStorage(); },
		[](StorageMod* m) { delete m; });
	factory->RegisterStorage(ShopStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new ShopStorage(); },
		[](StorageMod* m) { delete m; });
	factory->RegisterStorage(RestaurantStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new RestaurantStorage(); },
		[](StorageMod* m) { delete m; });
	factory->RegisterStorage(StallStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new StallStorage(); },
		[](StorageMod* m) { delete m; });
	factory->RegisterStorage(BookstoreStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new BookstoreStorage(); },
		[](StorageMod* m) { delete m; });
	factory->RegisterStorage(CheapClothingStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new CheapClothingStorage(); },
		[](StorageMod* m) { delete m; });
	factory->RegisterStorage(LuxuryClothingStorage::GetId(),
		[](const std::string&) -> StorageMod* { return new LuxuryClothingStorage(); },
		[](StorageMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModStorages(StorageFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModManufactures() {
	static vector<string> mods = { FarmManufacture::GetId(), RanchManufacture::GetId(), BurgerManufacture::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModManufactures(ManufactureFactory* factory) {
	factory->RegisterManufacture(FarmManufacture::GetId(),
		[](const std::string&) -> ManufactureMod* { return new FarmManufacture(); },
		[](ManufactureMod* m) { delete m; });
	factory->RegisterManufacture(RanchManufacture::GetId(),
		[](const std::string&) -> ManufactureMod* { return new RanchManufacture(); },
		[](ManufactureMod* m) { delete m; });
	factory->RegisterManufacture(BurgerManufacture::GetId(),
		[](const std::string&) -> ManufactureMod* { return new BurgerManufacture(); },
		[](ManufactureMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModManufactures(ManufactureFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModRoutes() {
	static vector<string> mods = { BusRoute::GetId(), TrainRoute::GetId(), AirRoute::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModRoutes(RouteFactory* factory) {
	factory->RegisterRoute(BusRoute::GetId(),
		[](const std::string& args) -> RouteMod* { return new BusRoute(args); },
		[](RouteMod* m) { delete m; });
	factory->RegisterRoute(TrainRoute::GetId(),
		[](const std::string& args) -> RouteMod* { return new TrainRoute(args); },
		[](RouteMod* m) { delete m; });
	factory->RegisterRoute(AirRoute::GetId(),
		[](const std::string& args) -> RouteMod* { return new AirRoute(args); },
		[](RouteMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModRoutes(RouteFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModStations() {
	static vector<string> mods = { BusStation::GetId(), TrainStation::GetId(), AirStation::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModStations(StationFactory* factory) {
	factory->RegisterStation(BusStation::GetId(),
		[](const std::string&) -> StationMod* { return new BusStation(); },
		[](StationMod* m) { delete m; },
		&BusStation::AssignRoads);
	factory->RegisterManualAssign(BusStation::GetId(), &BusStation::AssignManualRoads);
	factory->RegisterStation(TrainStation::GetId(),
		[](const std::string&) -> StationMod* { return new TrainStation(); },
		[](StationMod* m) { delete m; },
		&TrainStation::AssignRoads);
	factory->RegisterStation(AirStation::GetId(),
		[](const std::string&) -> StationMod* { return new AirStation(); },
		[](StationMod* m) { delete m; },
		&AirStation::AssignRoads);
}
extern "C" __declspec(dllexport) void FinishModStations(StationFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModVehicles() {
	static vector<string> mods = { SupercarVehicle::GetId(), SedanVehicle::GetId(), FastbackVehicle::GetId(), OffroadVehicle::GetId(), BugVehicle::GetId(), BusVehicle::GetId(), TruckBoxVehicle::GetId(), TruckFlatbedVehicle::GetId(), TruckDumpVehicle::GetId(), TruckTankerVehicle::GetId(), TruckReeferVehicle::GetId(), TrainVehicle::GetId(), PlaneVehicle::GetId(), BoatVehicle::GetId(), SpeedboatVehicle::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModVehicles(VehicleFactory* factory) {
	factory->RegisterVehicle(SedanVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new SedanVehicle(args); },
		[](VehicleMod* m) { delete m; }, &SedanVehicle::GetCategory);
	factory->RegisterVehicle(SupercarVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new SupercarVehicle(args); },
		[](VehicleMod* m) { delete m; }, &SupercarVehicle::GetCategory);
	factory->RegisterVehicle(FastbackVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new FastbackVehicle(args); },
		[](VehicleMod* m) { delete m; }, &FastbackVehicle::GetCategory);
	factory->RegisterVehicle(OffroadVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new OffroadVehicle(args); },
		[](VehicleMod* m) { delete m; }, &OffroadVehicle::GetCategory);
	factory->RegisterVehicle(BugVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new BugVehicle(args); },
		[](VehicleMod* m) { delete m; }, &BugVehicle::GetCategory);
	factory->RegisterVehicle(BusVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new BusVehicle(args); },
		[](VehicleMod* m) { delete m; }, &BusVehicle::GetCategory);
	factory->RegisterVehicle(TruckBoxVehicle::GetId(),
		[](const std::string&) -> VehicleMod* { return new TruckBoxVehicle(); },
		[](VehicleMod* m) { delete m; }, &TruckBoxVehicle::GetCategory);
	factory->RegisterVehicle(TruckFlatbedVehicle::GetId(),
		[](const std::string&) -> VehicleMod* { return new TruckFlatbedVehicle(); },
		[](VehicleMod* m) { delete m; }, &TruckFlatbedVehicle::GetCategory);
	factory->RegisterVehicle(TruckDumpVehicle::GetId(),
		[](const std::string&) -> VehicleMod* { return new TruckDumpVehicle(); },
		[](VehicleMod* m) { delete m; }, &TruckDumpVehicle::GetCategory);
	factory->RegisterVehicle(TruckTankerVehicle::GetId(),
		[](const std::string&) -> VehicleMod* { return new TruckTankerVehicle(); },
		[](VehicleMod* m) { delete m; }, &TruckTankerVehicle::GetCategory);
	factory->RegisterVehicle(TruckReeferVehicle::GetId(),
		[](const std::string&) -> VehicleMod* { return new TruckReeferVehicle(); },
		[](VehicleMod* m) { delete m; }, &TruckReeferVehicle::GetCategory);
	factory->RegisterVehicle(TrainVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new TrainVehicle(args); },
		[](VehicleMod* m) { delete m; }, &TrainVehicle::GetCategory);
	factory->RegisterVehicle(PlaneVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new PlaneVehicle(args); },
		[](VehicleMod* m) { delete m; }, &PlaneVehicle::GetCategory);
	factory->RegisterVehicle(BoatVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new BoatVehicle(args); },
		[](VehicleMod* m) { delete m; }, &BoatVehicle::GetCategory);
	factory->RegisterVehicle(SpeedboatVehicle::GetId(),
		[](const std::string& args) -> VehicleMod* { return new SpeedboatVehicle(args); },
		[](VehicleMod* m) { delete m; }, &SpeedboatVehicle::GetCategory);
}
extern "C" __declspec(dllexport) void FinishModVehicles(VehicleFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModAssets() {
	static vector<string> mods = { ContainerAsset::GetId(), WheatAsset::GetId(), BeefAsset::GetId(),
		BurgerAsset::GetId(), PistolAmmoAsset::GetId(), RifleAmmoAsset::GetId(),
		ShotgunAmmoAsset::GetId(), SniperAmmoAsset::GetId(),
		PistolWeaponAsset::GetId(), RifleWeaponAsset::GetId(),
		ShotgunWeaponAsset::GetId(), SniperWeaponAsset::GetId(), CameraWeaponAsset::GetId(),
		GrenadeAsset::GetId(), SmokeGrenadeAsset::GetId(), BookAsset::GetId(), CheapClothesAsset::GetId(), LuxuryClothesAsset::GetId(),
		BedFixtureAsset::GetId(0), BedFixtureAsset::GetId(1), BedFixtureAsset::GetId(2), BedFixtureAsset::GetId(3), BedFixtureAsset::GetId(4) };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModAssets(AssetFactory* factory) {
	factory->RegisterAsset(ContainerAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new ContainerAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(WheatAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new WheatAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(BeefAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new BeefAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(BurgerAsset::GetId(),
		[](const std::string& args) -> AssetMod* { return new BurgerAsset(args); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(PistolAmmoAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new PistolAmmoAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(RifleAmmoAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new RifleAmmoAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(ShotgunAmmoAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new ShotgunAmmoAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(SniperAmmoAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new SniperAmmoAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(PistolWeaponAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new PistolWeaponAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(RifleWeaponAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new RifleWeaponAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(ShotgunWeaponAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new ShotgunWeaponAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(SniperWeaponAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new SniperWeaponAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(CameraWeaponAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new CameraWeaponAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(GrenadeAsset::GetId(),
		[](const std::string& args) -> AssetMod* { return new GrenadeAsset(args); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(SmokeGrenadeAsset::GetId(),
		[](const std::string&) -> AssetMod* { return new SmokeGrenadeAsset(); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(BookAsset::GetId(),
		[](const std::string& args) -> AssetMod* { return new BookAsset(args); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(CheapClothesAsset::GetId(),
		[](const std::string& args) -> AssetMod* { return new CheapClothesAsset(args); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(LuxuryClothesAsset::GetId(),
		[](const std::string& args) -> AssetMod* { return new LuxuryClothesAsset(args); },
		[](AssetMod* m) { delete m; });
	factory->RegisterAsset(BedFixtureAsset::GetId(0), +[](const std::string&) -> AssetMod* { return new BedFixtureAsset(0); }, [](AssetMod* m) { delete m; });
	factory->RegisterAsset(BedFixtureAsset::GetId(1), +[](const std::string&) -> AssetMod* { return new BedFixtureAsset(1); }, [](AssetMod* m) { delete m; });
	factory->RegisterAsset(BedFixtureAsset::GetId(2), +[](const std::string&) -> AssetMod* { return new BedFixtureAsset(2); }, [](AssetMod* m) { delete m; });
	factory->RegisterAsset(BedFixtureAsset::GetId(3), +[](const std::string&) -> AssetMod* { return new BedFixtureAsset(3); }, [](AssetMod* m) { delete m; });
	factory->RegisterAsset(BedFixtureAsset::GetId(4), +[](const std::string&) -> AssetMod* { return new BedFixtureAsset(4); }, [](AssetMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModAssets(AssetFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModApps() {
	static vector<string> mods = { BounceApp::GetId(), NotesApp::GetId(), MusicApp::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModApps(AppFactory* factory) {
	factory->RegisterApp(BounceApp::GetId(),
		[](const std::string&) -> AppMod* { return new BounceApp(); },
		[](AppMod* m) { delete m; });
	factory->RegisterApp(NotesApp::GetId(),
		[](const std::string&) -> AppMod* { return new NotesApp(); },
		[](AppMod* m) { delete m; });
	factory->RegisterApp(MusicApp::GetId(),
		[](const std::string&) -> AppMod* { return new MusicApp(); },
		[](AppMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModApps(AppFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModPuzzles() {
	static vector<string> mods = { TetrisPuzzle::GetId(), AnyKeyPuzzle::GetId(), PokerPuzzle::GetId(), BurgerPuzzle::GetId(), MinerPuzzle::GetId(), TowerPuzzle::GetId(), ChasePuzzle::GetId(), RhythmPuzzle::GetId(), TubesPuzzle::GetId(), CoinsPuzzle::GetId(), DancePuzzle::GetId(), DodgePuzzle::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModPuzzles(PuzzleFactory* factory) {
	factory->RegisterPuzzle(TetrisPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new TetrisPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(AnyKeyPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new AnyKeyPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(DodgePuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new DodgePuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(DancePuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new DancePuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(CoinsPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new CoinsPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(TubesPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new TubesPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(RhythmPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new RhythmPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(ChasePuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new ChasePuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(TowerPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new TowerPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(MinerPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new MinerPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(BurgerPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new BurgerPuzzle(); },
		[](PuzzleMod* m) { delete m; });
	factory->RegisterPuzzle(PokerPuzzle::GetId(),
		[](const std::string&) -> PuzzleMod* { return new PokerPuzzle(); },
		[](PuzzleMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModPuzzles(PuzzleFactory* factory) {
}

extern "C" __declspec(dllexport) void* GetModWeapons() {
	static vector<string> mods = { PistolWeapon::GetId(), RifleWeapon::GetId(),
		ShotgunWeapon::GetId(), SniperWeapon::GetId(), CameraWeapon::GetId() };
	return (void*)&mods;
}
extern "C" __declspec(dllexport) void RegisterModWeapons(WeaponFactory* factory) {
	factory->RegisterWeapon(PistolWeapon::GetId(),
		[](const std::string& args) -> WeaponMod* { return new PistolWeapon(args); },
		[](WeaponMod* m) { delete m; });
	factory->RegisterWeapon(RifleWeapon::GetId(),
		[](const std::string&) -> WeaponMod* { return new RifleWeapon(); },
		[](WeaponMod* m) { delete m; });
	factory->RegisterWeapon(ShotgunWeapon::GetId(),
		[](const std::string&) -> WeaponMod* { return new ShotgunWeapon(); },
		[](WeaponMod* m) { delete m; });
	factory->RegisterWeapon(SniperWeapon::GetId(),
		[](const std::string&) -> WeaponMod* { return new SniperWeapon(); },
		[](WeaponMod* m) { delete m; });
	factory->RegisterWeapon(CameraWeapon::GetId(),
		[](const std::string& args) -> WeaponMod* { return new CameraWeapon(args); },
		[](WeaponMod* m) { delete m; });
}
extern "C" __declspec(dllexport) void FinishModWeapons(WeaponFactory* factory) {
}
