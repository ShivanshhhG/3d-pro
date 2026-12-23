#pragma once
#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;
UStaticMesh* ReadStreetMesh(const FString& Name, UMaterialInterface* Paint);
UStaticMesh* MakeEffectQuad(UMaterialInterface* Paint);
