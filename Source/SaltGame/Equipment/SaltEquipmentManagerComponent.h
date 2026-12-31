// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AbilitySystem/SaltAbilitySet.h"
#include "Components/PawnComponent.h"
#include "Net/Serialization/FastArraySerializer.h"

#include "SaltEquipmentManagerComponent.generated.h"

#define UE_API SALTGAME_API

class UActorComponent;
class USaltAbilitySystemComponent;
class USaltEquipmentDefinition;
class USaltEquipmentInstance;
class USaltEquipmentManagerComponent;
class UObject;
struct FFrame;
struct FSaltEquipmentList;
struct FNetDeltaSerializeInfo;
struct FReplicationFlags;

/** A single piece of applied equipment */
USTRUCT(BlueprintType)
struct FSaltAppliedEquipmentEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	FSaltAppliedEquipmentEntry()
	{}

	FString GetDebugString() const;

private:
	friend FSaltEquipmentList;
	friend USaltEquipmentManagerComponent;

	// The equipment class that got equipped
	UPROPERTY()
	TSubclassOf<USaltEquipmentDefinition> EquipmentDefinition;

	UPROPERTY()
	TObjectPtr<USaltEquipmentInstance> Instance = nullptr;

	// Authority-only list of granted handles
	UPROPERTY(NotReplicated)
	FSaltAbilitySet_GrantedHandles GrantedHandles;
};

/** List of applied equipment */
USTRUCT(BlueprintType)
struct FSaltEquipmentList : public FFastArraySerializer
{
	GENERATED_BODY()

	FSaltEquipmentList()
		: OwnerComponent(nullptr)
	{
	}

	FSaltEquipmentList(UActorComponent* InOwnerComponent)
		: OwnerComponent(InOwnerComponent)
	{
	}

public:
	//~FFastArraySerializer contract
	void PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize);
	void PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize);
	void PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize);
	//~End of FFastArraySerializer contract

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FSaltAppliedEquipmentEntry, FSaltEquipmentList>(Entries, DeltaParms, *this);
	}

	USaltEquipmentInstance* AddEntry(TSubclassOf<USaltEquipmentDefinition> EquipmentDefinition);
	void RemoveEntry(USaltEquipmentInstance* Instance);

private:
	USaltAbilitySystemComponent* GetAbilitySystemComponent() const;

	friend USaltEquipmentManagerComponent;

private:
	// Replicated list of equipment entries
	UPROPERTY()
	TArray<FSaltAppliedEquipmentEntry> Entries;

	UPROPERTY(NotReplicated)
	TObjectPtr<UActorComponent> OwnerComponent;
};

template<>
struct TStructOpsTypeTraits<FSaltEquipmentList> : public TStructOpsTypeTraitsBase2<FSaltEquipmentList>
{
	enum { WithNetDeltaSerializer = true };
};










/**
 * Manages equipment applied to a pawn
 */
UCLASS(MinimalAPI, BlueprintType, Const)
class USaltEquipmentManagerComponent : public UPawnComponent
{
	GENERATED_BODY()

public:
	UE_API USaltEquipmentManagerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly)
	UE_API USaltEquipmentInstance* EquipItem(TSubclassOf<USaltEquipmentDefinition> EquipmentDefinition);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly)
	UE_API void UnequipItem(USaltEquipmentInstance* ItemInstance);

	//~UObject interface
	UE_API virtual bool ReplicateSubobjects(class UActorChannel* Channel, class FOutBunch* Bunch, FReplicationFlags* RepFlags) override;
	//~End of UObject interface

	//~UActorComponent interface
	//virtual void EndPlay() override;
	UE_API virtual void InitializeComponent() override;
	UE_API virtual void UninitializeComponent() override;
	UE_API virtual void ReadyForReplication() override;
	//~End of UActorComponent interface

	/** Returns the first equipped instance of a given type, or nullptr if none are found */
	UFUNCTION(BlueprintCallable, BlueprintPure)
	UE_API USaltEquipmentInstance* GetFirstInstanceOfType(TSubclassOf<USaltEquipmentInstance> InstanceType);

 	/** Returns all equipped instances of a given type, or an empty array if none are found */
 	UFUNCTION(BlueprintCallable, BlueprintPure)
	UE_API TArray<USaltEquipmentInstance*> GetEquipmentInstancesOfType(TSubclassOf<USaltEquipmentInstance> InstanceType) const;

	template <typename T>
	T* GetFirstInstanceOfType()
	{
		return (T*)GetFirstInstanceOfType(T::StaticClass());
	}

private:
	UPROPERTY(Replicated)
	FSaltEquipmentList EquipmentList;
};

#undef UE_API
