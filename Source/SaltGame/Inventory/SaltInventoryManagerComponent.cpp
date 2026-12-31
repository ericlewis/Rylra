// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "SaltInventoryManagerComponent.h"

#include "Engine/ActorChannel.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "SaltInventoryItemDefinition.h"
#include "SaltInventoryItemInstance.h"
#include "NativeGameplayTags.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SaltInventoryManagerComponent)

class FLifetimeProperty;
struct FReplicationFlags;

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Salt_Inventory_Message_StackChanged, "Salt.Inventory.Message.StackChanged");

//////////////////////////////////////////////////////////////////////
// FSaltInventoryEntry

FString FSaltInventoryEntry::GetDebugString() const
{
	TSubclassOf<USaltInventoryItemDefinition> ItemDef;
	if (Instance != nullptr)
	{
		ItemDef = Instance->GetItemDef();
	}

	return FString::Printf(TEXT("%s (%d x %s)"), *GetNameSafe(Instance), StackCount, *GetNameSafe(ItemDef));
}

//////////////////////////////////////////////////////////////////////
// FSaltInventoryList

void FSaltInventoryList::PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize)
{
	for (int32 Index : RemovedIndices)
	{
		FSaltInventoryEntry& Stack = Entries[Index];
		BroadcastChangeMessage(Stack, /*OldCount=*/ Stack.StackCount, /*NewCount=*/ 0);
		Stack.LastObservedCount = 0;
	}
}

void FSaltInventoryList::PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize)
{
	for (int32 Index : AddedIndices)
	{
		FSaltInventoryEntry& Stack = Entries[Index];
		BroadcastChangeMessage(Stack, /*OldCount=*/ 0, /*NewCount=*/ Stack.StackCount);
		Stack.LastObservedCount = Stack.StackCount;
	}
}

void FSaltInventoryList::PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize)
{
	for (int32 Index : ChangedIndices)
	{
		FSaltInventoryEntry& Stack = Entries[Index];
		check(Stack.LastObservedCount != INDEX_NONE);
		BroadcastChangeMessage(Stack, /*OldCount=*/ Stack.LastObservedCount, /*NewCount=*/ Stack.StackCount);
		Stack.LastObservedCount = Stack.StackCount;
	}
}

void FSaltInventoryList::BroadcastChangeMessage(FSaltInventoryEntry& Entry, int32 OldCount, int32 NewCount)
{
	FSaltInventoryChangeMessage Message;
	Message.InventoryOwner = OwnerComponent;
	Message.Instance = Entry.Instance;
	Message.NewCount = NewCount;
	Message.Delta = NewCount - OldCount;

	UGameplayMessageSubsystem& MessageSystem = UGameplayMessageSubsystem::Get(OwnerComponent->GetWorld());
	MessageSystem.BroadcastMessage(TAG_Salt_Inventory_Message_StackChanged, Message);
}

USaltInventoryItemInstance* FSaltInventoryList::AddEntry(TSubclassOf<USaltInventoryItemDefinition> ItemDef, int32 StackCount)
{
	USaltInventoryItemInstance* Result = nullptr;

	check(ItemDef != nullptr);
 	check(OwnerComponent);

	AActor* OwningActor = OwnerComponent->GetOwner();
	check(OwningActor->HasAuthority());


	FSaltInventoryEntry& NewEntry = Entries.AddDefaulted_GetRef();
	NewEntry.Instance = NewObject<USaltInventoryItemInstance>(OwnerComponent->GetOwner());  //@TODO: Using the actor instead of component as the outer due to UE-127172
	NewEntry.Instance->SetItemDef(ItemDef);
	for (USaltInventoryItemFragment* Fragment : GetDefault<USaltInventoryItemDefinition>(ItemDef)->Fragments)
	{
		if (Fragment != nullptr)
		{
			Fragment->OnInstanceCreated(NewEntry.Instance);
		}
	}
	NewEntry.StackCount = StackCount;
	Result = NewEntry.Instance;

	//const USaltInventoryItemDefinition* ItemCDO = GetDefault<USaltInventoryItemDefinition>(ItemDef);
	MarkItemDirty(NewEntry);

	return Result;
}

void FSaltInventoryList::AddEntry(USaltInventoryItemInstance* Instance)
{
	unimplemented();
}

void FSaltInventoryList::RemoveEntry(USaltInventoryItemInstance* Instance)
{
	for (auto EntryIt = Entries.CreateIterator(); EntryIt; ++EntryIt)
	{
		FSaltInventoryEntry& Entry = *EntryIt;
		if (Entry.Instance == Instance)
		{
			EntryIt.RemoveCurrent();
			MarkArrayDirty();
		}
	}
}

TArray<USaltInventoryItemInstance*> FSaltInventoryList::GetAllItems() const
{
	TArray<USaltInventoryItemInstance*> Results;
	Results.Reserve(Entries.Num());
	for (const FSaltInventoryEntry& Entry : Entries)
	{
		if (Entry.Instance != nullptr) //@TODO: Would prefer to not deal with this here and hide it further?
		{
			Results.Add(Entry.Instance);
		}
	}
	return Results;
}

//////////////////////////////////////////////////////////////////////
// USaltInventoryManagerComponent

USaltInventoryManagerComponent::USaltInventoryManagerComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	, InventoryList(this)
{
	SetIsReplicatedByDefault(true);
}

void USaltInventoryManagerComponent::GetLifetimeReplicatedProps(TArray< FLifetimeProperty >& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ThisClass, InventoryList);
}

bool USaltInventoryManagerComponent::CanAddItemDefinition(TSubclassOf<USaltInventoryItemDefinition> ItemDef, int32 StackCount)
{
	//@TODO: Add support for stack limit / uniqueness checks / etc...
	return true;
}

USaltInventoryItemInstance* USaltInventoryManagerComponent::AddItemDefinition(TSubclassOf<USaltInventoryItemDefinition> ItemDef, int32 StackCount)
{
	USaltInventoryItemInstance* Result = nullptr;
	if (ItemDef != nullptr)
	{
		Result = InventoryList.AddEntry(ItemDef, StackCount);
		
		if (IsUsingRegisteredSubObjectList() && IsReadyForReplication() && Result)
		{
			AddReplicatedSubObject(Result);
		}
	}
	return Result;
}

void USaltInventoryManagerComponent::AddItemInstance(USaltInventoryItemInstance* ItemInstance)
{
	InventoryList.AddEntry(ItemInstance);
	if (IsUsingRegisteredSubObjectList() && IsReadyForReplication() && ItemInstance)
	{
		AddReplicatedSubObject(ItemInstance);
	}
}

void USaltInventoryManagerComponent::RemoveItemInstance(USaltInventoryItemInstance* ItemInstance)
{
	InventoryList.RemoveEntry(ItemInstance);

	if (ItemInstance && IsUsingRegisteredSubObjectList())
	{
		RemoveReplicatedSubObject(ItemInstance);
	}
}

TArray<USaltInventoryItemInstance*> USaltInventoryManagerComponent::GetAllItems() const
{
	return InventoryList.GetAllItems();
}

USaltInventoryItemInstance* USaltInventoryManagerComponent::FindFirstItemStackByDefinition(TSubclassOf<USaltInventoryItemDefinition> ItemDef) const
{
	for (const FSaltInventoryEntry& Entry : InventoryList.Entries)
	{
		USaltInventoryItemInstance* Instance = Entry.Instance;

		if (IsValid(Instance))
		{
			if (Instance->GetItemDef() == ItemDef)
			{
				return Instance;
			}
		}
	}

	return nullptr;
}

int32 USaltInventoryManagerComponent::GetTotalItemCountByDefinition(TSubclassOf<USaltInventoryItemDefinition> ItemDef) const
{
	int32 TotalCount = 0;
	for (const FSaltInventoryEntry& Entry : InventoryList.Entries)
	{
		USaltInventoryItemInstance* Instance = Entry.Instance;

		if (IsValid(Instance))
		{
			if (Instance->GetItemDef() == ItemDef)
			{
				++TotalCount;
			}
		}
	}

	return TotalCount;
}

bool USaltInventoryManagerComponent::ConsumeItemsByDefinition(TSubclassOf<USaltInventoryItemDefinition> ItemDef, int32 NumToConsume)
{
	AActor* OwningActor = GetOwner();
	if (!OwningActor || !OwningActor->HasAuthority())
	{
		return false;
	}

	//@TODO: N squared right now as there's no acceleration structure
	int32 TotalConsumed = 0;
	while (TotalConsumed < NumToConsume)
	{
		if (USaltInventoryItemInstance* Instance = USaltInventoryManagerComponent::FindFirstItemStackByDefinition(ItemDef))
		{
			InventoryList.RemoveEntry(Instance);
			++TotalConsumed;
		}
		else
		{
			return false;
		}
	}

	return TotalConsumed == NumToConsume;
}

void USaltInventoryManagerComponent::ReadyForReplication()
{
	Super::ReadyForReplication();

	// Register existing USaltInventoryItemInstance
	if (IsUsingRegisteredSubObjectList())
	{
		for (const FSaltInventoryEntry& Entry : InventoryList.Entries)
		{
			USaltInventoryItemInstance* Instance = Entry.Instance;

			if (IsValid(Instance))
			{
				AddReplicatedSubObject(Instance);
			}
		}
	}
}

bool USaltInventoryManagerComponent::ReplicateSubobjects(UActorChannel* Channel, class FOutBunch* Bunch, FReplicationFlags* RepFlags)
{
	bool WroteSomething = Super::ReplicateSubobjects(Channel, Bunch, RepFlags);

	for (FSaltInventoryEntry& Entry : InventoryList.Entries)
	{
		USaltInventoryItemInstance* Instance = Entry.Instance;

		if (Instance && IsValid(Instance))
		{
			WroteSomething |= Channel->ReplicateSubobject(Instance, *Bunch, *RepFlags);
		}
	}

	return WroteSomething;
}

//////////////////////////////////////////////////////////////////////
//

// UCLASS(Abstract)
// class USaltInventoryFilter : public UObject
// {
// public:
// 	virtual bool PassesFilter(USaltInventoryItemInstance* Instance) const { return true; }
// };

// UCLASS()
// class USaltInventoryFilter_HasTag : public USaltInventoryFilter
// {
// public:
// 	virtual bool PassesFilter(USaltInventoryItemInstance* Instance) const { return true; }
// };


