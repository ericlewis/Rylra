// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "GameplayTagContainer.h"
#include "SaltVerbMessage.h"
#include "Net/Serialization/FastArraySerializer.h"

#include "SaltVerbMessageReplication.generated.h"

class UObject;
struct FSaltVerbMessageReplication;
struct FNetDeltaSerializeInfo;

/**
 * Represents one verb message
 */
USTRUCT(BlueprintType)
struct FSaltVerbMessageReplicationEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	FSaltVerbMessageReplicationEntry()
	{}

	FSaltVerbMessageReplicationEntry(const FSaltVerbMessage& InMessage)
		: Message(InMessage)
	{
	}

	FString GetDebugString() const;

private:
	friend FSaltVerbMessageReplication;

	UPROPERTY()
	FSaltVerbMessage Message;
};

/** Container of verb messages to replicate */
USTRUCT(BlueprintType)
struct FSaltVerbMessageReplication : public FFastArraySerializer
{
	GENERATED_BODY()

	FSaltVerbMessageReplication()
	{
	}

public:
	void SetOwner(UObject* InOwner) { Owner = InOwner; }

	// Broadcasts a message from server to clients
	void AddMessage(const FSaltVerbMessage& Message);

	//~FFastArraySerializer contract
	void PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize);
	void PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize);
	void PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize);
	//~End of FFastArraySerializer contract

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FSaltVerbMessageReplicationEntry, FSaltVerbMessageReplication>(CurrentMessages, DeltaParms, *this);
	}

private:
	void RebroadcastMessage(const FSaltVerbMessage& Message);

private:
	// Replicated list of gameplay tag stacks
	UPROPERTY()
	TArray<FSaltVerbMessageReplicationEntry> CurrentMessages;
	
	// Owner (for a route to a world)
	UPROPERTY()
	TObjectPtr<UObject> Owner = nullptr;
};

template<>
struct TStructOpsTypeTraits<FSaltVerbMessageReplication> : public TStructOpsTypeTraitsBase2<FSaltVerbMessageReplication>
{
	enum
	{
		WithNetDeltaSerializer = true,
	};
};
