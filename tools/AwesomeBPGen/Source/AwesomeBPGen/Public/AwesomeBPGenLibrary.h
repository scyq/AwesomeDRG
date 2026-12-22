#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AwesomeBPGenLibrary.generated.h"

UCLASS()
class AWESOMEBPGEN_API UAwesomeBPGenLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "AwesomeBPGen")
	static FString Ping();

	/**
	 * 自动生成并编译 CrossGameArsenal 侦查兵传送门枪（Portal Gun v0.1）全部原生 UE4 资产：
	 * - ST_PortalGunConfig (UserDefinedStruct)
	 * - DT_PortalGunConfig (DataTable, 自动从 CsvFilePath 导入)
	 * - BP_PortalActor (Actor: 蓝/橙传送门、穿门动量守恒、防卡墙冷却、联机复制)
	 * - BP_PortalGunController (Actor: 接管侦查兵 3 号槽位 AGrapplingHookGun、替换 Low-Poly 枪模、左右键与 R 键发射/清除)
	 * - BP_ArsenalManager (Actor: 洞穴监听与定时扫描侦查兵并挂载控制器)
	 * - InitCave (Actor: DRG 原生洞穴入口，权威生成 BP_ArsenalManager)
	 *
	 * @param CsvFilePath portal_gun_config.csv 的硬盘绝对路径
	 * @return 全部编译并保存成功返回 true
	 */
	UFUNCTION(BlueprintCallable, Category = "AwesomeBPGen")
	static bool BuildScoutPortalGunMod(const FString& CsvFilePath);
};
