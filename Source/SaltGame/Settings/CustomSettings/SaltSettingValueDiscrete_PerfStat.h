// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "GameSettingValueDiscrete.h"

#include "SaltSettingValueDiscrete_PerfStat.generated.h"

enum class ESaltDisplayablePerformanceStat : uint8;
enum class ESaltStatDisplayMode : uint8;

class UObject;

UCLASS()
class USaltSettingValueDiscrete_PerfStat : public UGameSettingValueDiscrete
{
	GENERATED_BODY()
	
public:

	USaltSettingValueDiscrete_PerfStat();

	void SetStat(ESaltDisplayablePerformanceStat InStat);

	/** UGameSettingValue */
	virtual void StoreInitial() override;
	virtual void ResetToDefault() override;
	virtual void RestoreToInitial() override;

	/** UGameSettingValueDiscrete */
	virtual void SetDiscreteOptionByIndex(int32 Index) override;
	virtual int32 GetDiscreteOptionIndex() const override;
	virtual TArray<FText> GetDiscreteOptions() const override;

protected:
	/** UGameSettingValue */
	virtual void OnInitialized() override;
	
	void AddMode(FText&& Label, ESaltStatDisplayMode Mode);
protected:
	TArray<FText> Options;
	TArray<ESaltStatDisplayMode> DisplayModes;

	ESaltDisplayablePerformanceStat StatToDisplay;
	ESaltStatDisplayMode InitialMode;
};
