#include "StreetMesh.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Materials/MaterialInterface.h"

static UStaticMesh* FinishStreetMesh(const FMeshDescription& Data, UMaterialInterface* Paint)
{
    auto* Mesh=NewObject<UStaticMesh>(GetTransientPackage(),NAME_None,RF_Transient);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Paint,FName(TEXT("Paint"))));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild=true;
    Params.bBuildSimpleCollision=false;
    Params.bCommitMeshDescription=false;
    TArray<const FMeshDescription*> Descriptions{&Data};
    Mesh->BuildFromMeshDescriptions(Descriptions,Params);
    return Mesh;
}

// A single 1 m quad for all instanced effects. Author the axes explicitly so
// increasing U always runs from the emission point toward the impact.
UStaticMesh* MakeEffectQuad(UMaterialInterface* Paint)
{
    FMeshDescription Data;
    FStaticMeshAttributes Attr(Data);
    Attr.Register();
    const FPolygonGroupID Group=Data.CreatePolygonGroup();
    Attr.GetPolygonGroupMaterialSlotNames()[Group]=FName(TEXT("Paint"));
    auto UVs=Attr.GetVertexInstanceUVs();
    UVs.SetNumChannels(1);
    for (int32 K=0;K<4;++K)
        Attr.GetVertexPositions()[Data.CreateVertex()]=FVector3f(K%2?50.f:-50.f,K/2?50.f:-50.f,0.f);
    TArray<FVertexInstanceID> Corners;
    for (int32 K : {0,2,1,1,2,3})
    {
        const auto V=Data.CreateVertexInstance(FVertexID(K));
        Attr.GetVertexInstanceNormals()[V]=FVector3f(0,0,1);
        Attr.GetVertexInstanceTangents()[V]=FVector3f(1,0,0);
        Attr.GetVertexInstanceBinormalSigns()[V]=1.f;
        UVs.Set(V,0,FVector2f(float(K%2),float(K/2)));
        Corners.Add(V);
        if (Corners.Num()==3)
        {
            Data.CreateTriangle(Group,Corners);
            Corners.Reset();
        }
    }
    return FinishStreetMesh(Data,Paint);
}

UStaticMesh* ReadStreetMesh(const FString& Name, UMaterialInterface* Paint)
{
    TArray<uint8> Bytes;
    if (!Paint || !FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("District")/(Name+TEXT(".street")))) || Bytes.Num()<8)
        return nullptr;
    FMemoryReader Reader(Bytes);
    int32 Points=0, Indices=0;
    Reader<<Points<<Indices;
    if(Points<=0 || Points>100000 || Indices<=0 || Indices>600000 || Indices%3 ||
       Bytes.Num()!=8+Points*16+Indices*4) return nullptr;

    FMeshDescription Data;
    FStaticMeshAttributes Attr(Data);
    Attr.Register();
    auto Positions=Attr.GetVertexPositions();
    auto Normals=Attr.GetVertexInstanceNormals();
    auto Tangents=Attr.GetVertexInstanceTangents();
    auto Signs=Attr.GetVertexInstanceBinormalSigns();
    auto Colors=Attr.GetVertexInstanceColors();
    auto UVs=Attr.GetVertexInstanceUVs();
    const bool HasCards=Name.StartsWith(TEXT("Wood"));
    const bool FlowerBox=Name==TEXT("Vines");
    const bool Wind=HasCards || FlowerBox || Name==TEXT("Blossom") || Name==TEXT("Maple");
    UVs.SetNumChannels(Wind?2:1);
    const FPolygonGroupID Group=Data.CreatePolygonGroup();
    Attr.GetPolygonGroupMaterialSlotNames()[Group]=FName(TEXT("Paint"));
    TArray<FVector4f> Palette;
    TArray<uint32> CardCorners;
    TArray<FVector2f> Sway;
    TArray<FVector3f> Smooth;
    Smooth.Init(FVector3f::ZeroVector,Points);
    for (int32 I=0; I<Points; ++I)
    {
        FVector3f P;
        uint32 RGB;
        Reader<<P.X<<P.Y<<P.Z<<RGB;
        CardCorners.Add(HasCards ? RGB>>24 : 0);
        if(P.ContainsNaN()) return nullptr;
        if (Wind)
        {
            // Preserve the original woodland card corner encoding. Market
            // leaves pack a continuous tip weight in the same high byte.
            const uint32 Tag=RGB>>24;
            const float Tip=HasCards ? (Tag>=3?1.f:0.f) : float(Tag)/255.f;
            const float Bend=FlowerBox ? 0.f : FMath::Clamp((P.Z-115.f)/(HasCards?655.f:290.f),0.f,1.f);
            Sway.Emplace(Bend*Bend,Tip);
        }
        Positions[Data.CreateVertex()]=P;
        const FLinearColor C=FLinearColor::FromSRGBColor(FColor((RGB>>16)&255,(RGB>>8)&255,RGB&255));
        Palette.Emplace(C.R,C.G,C.B,1.f);
    }
    TArray<int32> Ids;
    Ids.SetNumUninitialized(Indices);
    Reader.Serialize(Ids.GetData(),Indices*4);
    for (int32 K : Ids) if (!Smooth.IsValidIndex(K)) return nullptr;
    for(int32 J=0;J<Indices;J+=3)
    {
        const FVector3f P=Positions[FVertexID(Ids[J])];
        const auto N=FVector3f::CrossProduct(Positions[FVertexID(Ids[J+2])]-P,Positions[FVertexID(Ids[J+1])]-P).GetSafeNormal();
        for(int32 A=0;A<3;++A) Smooth[Ids[J+A]]+=N;
    }
    TArray<FVertexInstanceID> Corners;
    for(int32 K : Ids)
    {
        const auto V=Data.CreateVertexInstance(FVertexID(K));
        auto N=Smooth[K].GetSafeNormal();
        if(N.IsNearlyZero()) N=FVector3f(0,0,1);
        Normals[V]=N;
        Tangents[V]=FVector3f::CrossProduct(N,FMath::Abs(N.Z)>.95f?FVector3f(1,0,0):FVector3f(0,0,1)).GetSafeNormal();
        Signs[V]=1.f;
        const uint32 Corner=CardCorners[K];
        UVs.Set(V,0,Corner==0 ? FVector2f(HasCards?2.f:0.f,0.f) : FVector2f(Corner==2 || Corner==3 ? 1.f : 0.f, Corner==1 || Corner==2 ? 1.f : 0.f));
        if (Wind) UVs.Set(V,1,Sway[K]);
        Colors[V]=Palette[K];
        Corners.Add(V);
        if(Corners.Num()==3)
        {
            Data.CreateTriangle(Group,Corners);
            Corners.Reset();
        }
    }
    return FinishStreetMesh(Data,Paint);
}
