#pragma once

#include "CoreMinimal.h"

// Runtime selection and the cooker share the same list. Neither the level nor the
// base Salt plugin references the three assembled instances until play begins.
namespace RylraTraders
{
	inline constexpr const TCHAR* Appearances[] = {
		TEXT("/MetaHumanCrowdContent/Instances/MHI_g0_bbody_2_fface_12_v0.MHI_g0_bbody_2_fface_12_v0"),
		TEXT("/MetaHumanCrowdContent/Instances/MHI_g6_bbody_1_fface_5_v6.MHI_g6_bbody_1_fface_5_v6"),
		TEXT("/MetaHumanCrowdContent/Instances/MHI_g3_bbody_9_fface_45_v3.MHI_g3_bbody_9_fface_45_v3")
	};
	inline constexpr const TCHAR* ActorClass = TEXT("/MetaHumanCrowd/BP_CrowdActor.BP_CrowdActor_C");
}
