// Game rules, flashlight, ghost, audio and post-processing (ported from the web demo).
#include "HorrorDirector.h"
#include "HorrorUI.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureLightProfile.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/PlayerController.h"
#include "Fonts/CompositeFont.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "CollisionQueryParams.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogHorror, Log, All);

static FVector J(double X, double Y, double Z) { return FVector(X * 100.0, Z * 100.0, Y * 100.0); }
static constexpr float EYE = 1.6f, SCARE_AT = 0.7f, SHOW_GHOST_AT = 0.55f;
static float Damp(float A, float B, float Lambda, float Dt) { return FMath::Lerp(A, B, 1.f - FMath::Exp(-Lambda * Dt)); }
static float Smooth(float U) { U = FMath::Clamp(U, 0.f, 1.f); return U * U * (3.f - 2.f * U); }
static FVector2D DirV(EDir D) { switch (D) { case EDir::N: return FVector2D(0, -1); case EDir::E: return FVector2D(1, 0); case EDir::S: return FVector2D(0, 1); default: return FVector2D(-1, 0); } }
static float YawOf(EDir D) { switch (D) { case EDir::N: return -90.f; case EDir::E: return 0.f; case EDir::S: return 90.f; default: return 180.f; } }
static EDir LeftOf(EDir D) { switch (D) { case EDir::N: return EDir::W; case EDir::W: return EDir::S; case EDir::S: return EDir::E; default: return EDir::N; } }
static EDir RightOf(EDir D) { switch (D) { case EDir::N: return EDir::E; case EDir::E: return EDir::S; case EDir::S: return EDir::W; default: return EDir::N; } }
static EDir BackOf(EDir D) { switch (D) { case EDir::N: return EDir::S; case EDir::S: return EDir::N; case EDir::E: return EDir::W; default: return EDir::E; } }
static TCHAR DirChar(EDir D) { switch (D) { case EDir::N: return 'N'; case EDir::E: return 'E'; case EDir::S: return 'S'; default: return 'W'; } }
static EDir CharDir(TCHAR C) { switch (C) { case 'N': return EDir::N; case 'E': return EDir::E; case 'S': return EDir::S; default: return EDir::W; } }
static float NearestYaw(float Target, float Cur) { return Target + 360.f * FMath::RoundToFloat((Cur - Target) / 360.f); }
// rotate a JS xz direction by angle A around +y (same as three.js rotateY)
static FVector2D RotY(FVector2D V, float A) { return FVector2D(V.X * FMath::Cos(A) + V.Y * FMath::Sin(A), -V.X * FMath::Sin(A) + V.Y * FMath::Cos(A)); }

struct FNodeDef { FVector2D Pos; int32 Area; };
static const TMap<FName, FNodeDef>& Nodes()
{
	static TMap<FName, FNodeDef> M = { {TEXT("S"), {FVector2D(0, 3.05), 0}}, {TEXT("A"), {FVector2D(0, 0), 1}}, {TEXT("B"), {FVector2D(6, 0), 1}}, {TEXT("C"), {FVector2D(12, 0), 1}}, {TEXT("T"), {FVector2D(16.35, 0), 2}} };
	return M;
}
struct FLinkDef { FName To; EDir Face; FString Label; bool Door; };
static const TMap<FString, FLinkDef>& Links()
{
	static TMap<FString, FLinkDef> M = {
		{TEXT("S.N"), {TEXT("A"), EDir::E, TEXT("走出去"), true}},
		{TEXT("A.S"), {TEXT("S"), EDir::S, TEXT("進入儲藏室"), true}},
		{TEXT("A.E"), {TEXT("B"), EDir::E, TEXT(""), false}},
		{TEXT("B.E"), {TEXT("C"), EDir::E, TEXT(""), false}},
		{TEXT("B.W"), {TEXT("A"), EDir::W, TEXT(""), false}},
		{TEXT("C.E"), {TEXT("T"), EDir::E, TEXT("進入書房"), true}},
		{TEXT("C.W"), {TEXT("B"), EDir::W, TEXT(""), false}},
		{TEXT("T.W"), {TEXT("C"), EDir::W, TEXT("回到走廊"), true}} };
	return M;
}
static FString Key(FName Node, EDir D) { return Node.ToString() + TEXT(".") + FString::Chr(DirChar(D)); }

const TArray<FParamDef>& AHorrorDirector::ParamDefs()
{
	static TArray<FParamDef> D = {
		{TEXT("batterySec"),   TEXT("一顆電池可照"),         20, 300, 5, 100, TEXT("秒")},
		{TEXT("switchOnCost"), TEXT("每次開燈額外耗電"),     0, 10, 0.5f, 1, TEXT("秒")},
		{TEXT("startupDelay"), TEXT("開燈啟動時間"),         0, 2, 0.1f, 0.6f, TEXT("秒")},
		{TEXT("ghostRiseSec"), TEXT("在黑暗中多久會被抓"),   5, 60, 1, 18, TEXT("秒")},
		{TEXT("ghostDecay"),   TEXT("開燈時鬼退開的速度"),   0, 2, 0.05f, 0.5f, TEXT("倍")},
		{TEXT("scareKnock"),   TEXT("開燈嚇退鬼的量"),       0, 100, 5, 35, TEXT("%")},
		{TEXT("adaptSec"),     TEXT("眼睛適應黑暗"),         1, 20, 0.5f, 5, TEXT("秒")},
		{TEXT("adaptMax"),     TEXT("適應後看得到的亮度"),   0, 40, 1, 18, TEXT("%")},
		{TEXT("dimAt"),        TEXT("電量低於多少開始變暗"), 0, 60, 1, 25, TEXT("%")},
		{TEXT("flickerAt"),    TEXT("電量低於多少開始閃爍"), 0, 40, 1, 10, TEXT("%")},
		{TEXT("reloadSec"),    TEXT("換電池時間"),           0, 6, 0.5f, 2.5f, TEXT("秒")},
		{TEXT("walkSpeed"),    TEXT("走路速度"),             1, 8, 0.5f, 3.5f, TEXT("公尺/秒")},
		{TEXT("turnSec"),      TEXT("轉頭時間"),             0.1f, 1.5f, 0.05f, 0.45f, TEXT("秒")},
		{TEXT("respawnFloor"), TEXT("重生時保證的最低電量"), 0, 100, 5, 50, TEXT("%")},
		{TEXT("beamAngle"),    TEXT("光束角度"),             10, 45, 1, 24, TEXT("度")},
		{TEXT("beamPower"),    TEXT("手電筒亮度"),           5, 120, 1, 28, TEXT("")},
		{TEXT("exposure"),     TEXT("畫面曝光"),             0.4f, 3, 0.05f, 1, TEXT("倍")},
		{TEXT("spares"),       TEXT("場景裡的備用電池"),     0, 2, 1, 2, TEXT("顆")} };
	return D;
}

static const TCHAR* NoteTitles[3] = { TEXT(""), TEXT("紙條（一）"), TEXT("紙條（二）") };
static const TCHAR* NoteBodies[3] = { TEXT(""),
	TEXT("它不喜歡光。\n只要手電筒還亮著，它就不會靠近。\n\n可是電池撐不了多久。\n\n還有——牆上那些字，\n只有在黑暗裡才看得見。"),
	TEXT("抽屜的密碼，我寫在走廊的牆上了。\n照著順序：一、二、三。\n\n關掉燈，等眼睛習慣黑暗，\n字就會浮出來。\n\n別等太久。它也在等。") };
static const int32 LockCode[3] = { 4, 1, 7 };

AHorrorDirector::AHorrorDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
}

UMaterialInstanceDynamic* AHorrorDirector::Simple(FLinearColor C, float Rough, float Metal, FLinearColor Em, float EmStr)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(MSimple, this);
	M->SetVectorParameterValue(TEXT("Color"), C);
	M->SetScalarParameterValue(TEXT("Rough"), Rough);
	M->SetScalarParameterValue(TEXT("Metal"), Metal);
	M->SetVectorParameterValue(TEXT("Emissive"), Em);
	M->SetScalarParameterValue(TEXT("EmissiveStr"), EmStr);
	Keep.Add(M);
	return M;
}

void AHorrorDirector::LoadLook()
{
	Look = {
		{TEXT("FlashCd"), 2600}, {TEXT("FlashInner"), 0.32f}, {TEXT("FlashFog"), 3.0f}, {TEXT("FlashRadius"), 2200},
		{TEXT("Fill"), 0.9f}, {TEXT("FillRadius"), 1600},
		{TEXT("LampLm"), 4000}, {TEXT("BulbEm"), 25}, {TEXT("FarInt"), 300}, {TEXT("FarRadius"), 2000}, {TEXT("FarFog"), 1.0f}, {TEXT("HandInt"), 150}, {TEXT("ScareDist"), 120}, {TEXT("GI"), 1.6f},
		{TEXT("Exp"), -7.2f}, {TEXT("ExpLit"), 2.6f}, {TEXT("ExpAdapt"), 1.4f},
		{TEXT("FogDensity"), 0.05f}, {TEXT("FogScatter"), 0.72f}, {TEXT("FogExt"), 1.0f},
		{TEXT("Fov"), 86}, {TEXT("LookYaw"), 15}, {TEXT("LookPitch"), 17},
		{TEXT("DeskYaw"), 90}, {TEXT("FuseYaw"), 180}, {TEXT("ShelfYaw"), -90}, {TEXT("GhostYaw"), 0}, {TEXT("FlashYaw"), -90},
		{TEXT("CardFlip"), 0}, {TEXT("CardPitch"), 0}, {TEXT("FloorCardYaw"), 0},
		{TEXT("MarkGlow"), 3.0f}, {TEXT("GhostEm"), 1.0f}, {TEXT("GlintGlow"), 4.0f}, {TEXT("Bloom"), 0.7f}, {TEXT("Grain"), 0.3f} };
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Look.txt"))))
	{
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		for (const FString& Ln : Lines)
		{
			FString K, V;
			if (!Ln.StartsWith(TEXT("#")) && Ln.Split(TEXT("="), &K, &V)) Look.Add(K.TrimStartAndEnd(), FCString::Atof(*V.TrimStartAndEnd()));
		}
	}
}

void AHorrorDirector::LoadParams()
{
	for (const FParamDef& D : ParamDefs()) P.Add(D.Key, D.Def);
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectSavedDir() / TEXT("FlashlightParams.txt"))))
	{
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		for (const FString& Ln : Lines) { FString K, V; if (Ln.Split(TEXT("="), &K, &V) && P.Contains(K)) P[K] = FCString::Atof(*V); }
	}
}
void AHorrorDirector::SaveParams()
{
	if (bAuto) return;
	FString Out;
	for (const FParamDef& D : ParamDefs()) Out += FString::Printf(TEXT("%s=%g\n"), D.Key, P[D.Key]);
	FFileHelper::SaveStringToFile(Out, *(FPaths::ProjectSavedDir() / TEXT("FlashlightParams.txt")));
}
void AHorrorDirector::SetParam(const FString& K, float V) { P.Add(K, V); SaveParams(); if (K == TEXT("spares")) ApplyWorldState(false); }
void AHorrorDirector::ResetParams() { for (const FParamDef& D : ParamDefs()) P.Add(D.Key, D.Def); SaveParams(); ApplyWorldState(false); }

// ======================================================================
void AHorrorDirector::BeginPlay()
{
	Super::BeginPlay();
	bAutoPlay = FParse::Param(FCommandLine::Get(), TEXT("autoplay"));
	bAuto = bAutoPlay || FParse::Param(FCommandLine::Get(), TEXT("autotest"));
	LoadLook();
	LoadParams();
	if (bAuto) for (const FParamDef& D : ParamDefs()) P.Add(D.Key, D.Def);

	Cube = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Cylinder = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SphereMesh = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Cone = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cone.Cone"));
	Plane = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane"));
	MSimple = Load<UMaterialInterface>(TEXT("/Game/Materials/M_Simple.M_Simple"));
	MGlow = Load<UMaterialInterface>(TEXT("/Game/Materials/M_Glow.M_Glow"));
	MGlint = Load<UMaterialInterface>(TEXT("/Game/Materials/M_Glint.M_Glint"));
	MPicture = Load<UMaterialInterface>(TEXT("/Game/Materials/M_Picture.M_Picture"));
	for (const TCHAR* N : { TEXT("Wallpaper"), TEXT("StudyPaper"), TEXT("Wainscot"), TEXT("Plaster"), TEXT("Ceiling"), TEXT("Concrete"), TEXT("Terrazzo"),
		TEXT("WoodFloor"), TEXT("DarkWood"), TEXT("DoorWood"), TEXT("Iron"), TEXT("Rug"), TEXT("Photo"), TEXT("Portrait") })
		Mat.Add(N, Load<UMaterialInterface>(FString::Printf(TEXT("/Game/Materials/MI_%s.MI_%s"), N, N)));
	{
		UMaterialInstanceDynamic* P2 = UMaterialInstanceDynamic::Create(Mat[TEXT("Photo")], this); P2->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.8f, 0.85f, 0.9f)); Keep.Add(P2); Mat.Add(TEXT("Photo2"), P2);
		UMaterialInstanceDynamic* P3 = UMaterialInstanceDynamic::Create(Mat[TEXT("Portrait")], this); P3->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.6f, 0.55f, 0.5f)); Keep.Add(P3); Mat.Add(TEXT("Photo3"), P3);
	}
	Mat.Add(TEXT("Brass"), Simple(FLinearColor(0.75f, 0.55f, 0.25f), 0.35f, 1));
	Mat.Add(TEXT("DarkBrass"), Simple(FLinearColor(0.42f, 0.33f, 0.16f), 0.4f, 1));
	Mat.Add(TEXT("Cord"), Simple(FLinearColor(0.02f, 0.02f, 0.02f), 0.6f));
	Mat.Add(TEXT("Enamel"), Simple(FLinearColor(0.32f, 0.36f, 0.3f), 0.35f));
	Mat.Add(TEXT("GlassDead"), Simple(FLinearColor(0.2f, 0.19f, 0.17f), 0.1f));
	Mat.Add(TEXT("Lace"), Simple(FLinearColor(0.62f, 0.58f, 0.5f), 0.95f));
	Mat.Add(TEXT("Ceramic"), Simple(FLinearColor(0.7f, 0.72f, 0.72f), 0.15f));
	Mat.Add(TEXT("Paper"), Simple(FLinearColor(0.72f, 0.68f, 0.58f), 0.85f));
	Mat.Add(TEXT("Ink"), Simple(FLinearColor(0.04f, 0.04f, 0.06f), 0.6f));
	Mat.Add(TEXT("BatBody"), Simple(FLinearColor(0.03f, 0.03f, 0.03f), 0.4f));
	Mat.Add(TEXT("BatLabel"), Simple(FLinearColor(0.75f, 0.35f, 0.05f), 0.35f, 0.6f));
	Mat.Add(TEXT("FuseGlass"), Simple(FLinearColor(0.6f, 0.65f, 0.65f), 0.08f));
	Mat.Add(TEXT("Cream"), Simple(FLinearColor(0.6f, 0.56f, 0.46f), 0.5f));
	Mat.Add(TEXT("Switch"), Simple(FLinearColor(0.1f, 0.08f, 0.06f), 0.5f));
	Mat.Add(TEXT("Mat"), Simple(FLinearColor(0.55f, 0.5f, 0.42f), 0.9f));
	Mat.Add(TEXT("Led"), Simple(FLinearColor(0.2f, 0.01f, 0.01f), 0.3f, 0, FLinearColor(1.f, 0.08f, 0.04f), 40.f));
	for (const TCHAR* N : { TEXT("ambience"), TEXT("light_hum"), TEXT("flash_click"), TEXT("footsteps"), TEXT("ghost_breath"), TEXT("ghost_steps"), TEXT("heartbeat"),
		TEXT("jumpscare"), TEXT("door_creak"), TEXT("power_on"), TEXT("reload"), TEXT("pickup"), TEXT("unlock"), TEXT("escape"), TEXT("drone") })
		Snd.Add(N, Load<USoundBase>(FString::Printf(TEXT("/Game/Audio/S_%s.S_%s"), N, N)));
	KeyArt = Load<UTexture2D>(TEXT("/Game/Tex/T_keyart.T_keyart"));
	const FString FontDir = FPaths::ProjectContentDir() / TEXT("Fonts");
	FontSans = MakeShared<FStandaloneCompositeFont>(NAME_None, FontDir / TEXT("NotoSansTC-Regular.otf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	FontSansMed = MakeShared<FStandaloneCompositeFont>(NAME_None, FontDir / TEXT("NotoSansTC-Medium.otf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	FontSerif = MakeShared<FStandaloneCompositeFont>(NAME_None, FontDir / TEXT("NotoSerifTC-SemiBold.otf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);

	Atten = NewObject<USoundAttenuation>(this); Keep.Add(Atten);
	{
		FSoundAttenuationSettings& A = Atten->Attenuation;
		A.bAttenuate = true; A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(120.f, 0, 0);
		A.FalloffDistance = 2400.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	}

	BuildWorld();
	BuildItems();

	// ---- camera and the hand-held flashlight
	Cam = NewObject<UCameraComponent>(this);
	Cam->SetupAttachment(Root);
	Cam->SetFieldOfView(L(TEXT("Fov")));
	Cam->bConstrainAspectRatio = false;
	Cam->RegisterComponent(); Keep.Add(Cam);
	Hand = NewObject<USceneComponent>(this); Hand->SetupAttachment(Cam); Hand->RegisterComponent(); Keep.Add(Hand);
	if (UStaticMesh* FM = Load<UStaticMesh>(TEXT("/Game/Models/Flashlight/flashlight.flashlight")))
	{
		const FBox Bb = FM->GetBoundingBox();
		const float S = 26.f / FMath::Max(Bb.GetSize().X, Bb.GetSize().Y);
		const FRotator R(0, L(TEXT("FlashYaw")), 0);
		FlashModel = Mesh(FM, nullptr, Hand, -R.RotateVector(Bb.GetCenter() * S), R, FVector(S), false, false);
	}
	if (FlashModel) FlashModel->SetLightingChannels(true, true, false);
	HandLight = NewObject<UPointLightComponent>(this);
	HandLight->SetupAttachment(Hand);
	HandLight->SetMobility(EComponentMobility::Movable);
	HandLight->SetUseInverseSquaredFalloff(false);
	HandLight->SetLightFalloffExponent(1.0f);
	HandLight->SetAttenuationRadius(60.f);
	HandLight->SetCastShadows(false);
	HandLight->SetLightingChannels(false, true, false);
	HandLight->SetLightColor(FLinearColor(0.75f, 0.8f, 1.0f));
	HandLight->SetRelativeLocation(FVector(-6, -18, 16));
	HandLight->RegisterComponent(); Keep.Add(HandLight);
	LensMID = Simple(FLinearColor(0.9f, 0.9f, 0.85f), 0.1f, 0, FLinearColor(1.f, 0.92f, 0.78f), 0);
	LensGlow = Mesh(SphereMesh, LensMID, Hand, FVector(13.2f, 0, 0), FRotator::ZeroRotator, FVector(0.03f, 0.042f, 0.042f), false, false);

	Flash = NewObject<USpotLightComponent>(this);
	Flash->SetupAttachment(Root);
	Flash->SetMobility(EComponentMobility::Movable);
	Flash->SetIntensityUnits(ELightUnits::Candelas);
	Flash->SetAttenuationRadius(L(TEXT("FlashRadius")));
	Flash->SetSourceRadius(1.2f);
	Flash->SetCastShadows(true);
	Flash->SetVolumetricScatteringIntensity(L(TEXT("FlashFog")));
	if (UTextureLightProfile* IES = Load<UTextureLightProfile>(TEXT("/Game/Tex/flashlight.flashlight"))) { Flash->SetIESTexture(IES); Flash->SetUseIESBrightness(false); }
	Flash->RegisterComponent(); Keep.Add(Flash);

	// wide, gently falling-off spill so the far end of a corridor still reads
	FlashFar = NewObject<USpotLightComponent>(this);
	FlashFar->SetupAttachment(Root);
	FlashFar->SetMobility(EComponentMobility::Movable);
	FlashFar->SetUseInverseSquaredFalloff(false);
	FlashFar->SetLightFalloffExponent(2.0f);
	FlashFar->SetAttenuationRadius(L(TEXT("FarRadius")));
	FlashFar->SetSourceRadius(1.2f);
	FlashFar->SetCastShadows(true);
	FlashFar->SetVolumetricScatteringIntensity(L(TEXT("FarFog")));
	FlashFar->SetSpecularScale(0.5f);
	FlashFar->RegisterComponent(); Keep.Add(FlashFar);

	Fill = NewObject<UPointLightComponent>(this);
	Fill->SetupAttachment(Cam);
	Fill->SetMobility(EComponentMobility::Movable);
	Fill->SetUseInverseSquaredFalloff(false);
	Fill->SetLightFalloffExponent(1.2f);
	Fill->SetAttenuationRadius(L(TEXT("FillRadius")));
	Fill->SetCastShadows(false);
	Fill->SetLightColor(FLinearColor(0.55f, 0.66f, 1.0f));
	Fill->SetVolumetricScatteringIntensity(0);
	Fill->SetIndirectLightingIntensity(0);
	Fill->SetSpecularScale(0.25f);
	Fill->SetRelativeLocation(FVector(-20, 0, 30));
	Fill->RegisterComponent(); Keep.Add(Fill);

	Lamp = NewObject<UPointLightComponent>(this);
	Lamp->SetupAttachment(Root);
	Lamp->SetMobility(EComponentMobility::Movable);
	Lamp->SetIntensityUnits(ELightUnits::Lumens);
	Lamp->SetIntensity(0);
	Lamp->SetSourceRadius(4.5f);
	Lamp->SetAttenuationRadius(1400);
	Lamp->SetLightColor(FLinearColor(1.f, 0.78f, 0.52f));
	Lamp->SetVolumetricScatteringIntensity(0.6f);
	Lamp->SetRelativeLocation(J(16.5f, 2.04f, 0));
	Lamp->RegisterComponent(); Keep.Add(Lamp);

	Fog = NewObject<UExponentialHeightFogComponent>(this);
	Fog->SetupAttachment(Root);
	Fog->RegisterComponent(); Keep.Add(Fog);
	Fog->SetFogDensity(L(TEXT("FogDensity")));
	Fog->SetFogHeightFalloff(0.001f);
	Fog->SetFogInscatteringColor(FLinearColor::Black);
	Fog->SetDirectionalInscatteringColor(FLinearColor::Black);
	Fog->SetVolumetricFog(true);
	Fog->SetVolumetricFogScatteringDistribution(L(TEXT("FogScatter")));
	Fog->SetVolumetricFogExtinctionScale(L(TEXT("FogExt")));
	Fog->SetVolumetricFogAlbedo(FColor(225, 225, 225));
	Fog->SetVolumetricFogDistance(2400.f);

	// ---- ghost
	GhostRoot = NewObject<USceneComponent>(this); GhostRoot->SetupAttachment(Root); GhostRoot->RegisterComponent(); Keep.Add(GhostRoot);
	GhostEar = NewObject<USceneComponent>(this); GhostEar->SetupAttachment(Root); GhostEar->RegisterComponent(); Keep.Add(GhostEar);
	if (USkeletalMesh* SK = Load<USkeletalMesh>(TEXT("/Game/Models/Ghost/ghost.ghost")))
	{
		GhostMesh = NewObject<USkeletalMeshComponent>(this);
		GhostMesh->SetupAttachment(GhostRoot);
		GhostMesh->SetSkeletalMeshAsset(SK);
		const float S = 162.f / FMath::Max(1.f, (float)SK->GetBounds().BoxExtent.Z * 2.f);
		GhostMesh->SetRelativeScale3D(FVector(S));
		GhostMesh->SetRelativeRotation(FRotator(0, L(TEXT("GhostYaw")), 0));
		const FVector BO = SK->GetBounds().Origin;   // keep the body centred on the spot it stands on
		GhostMesh->SetRelativeLocation(FRotator(0, L(TEXT("GhostYaw")), 0).RotateVector(FVector(-BO.X * S, -BO.Y * S, 0)));
		UE_LOG(LogHorror, Display, TEXT("Ghost bounds origin %s extent %s scale %.2f"), *BO.ToString(), *SK->GetBounds().BoxExtent.ToString(), S);
		GhostMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GhostMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		GhostMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		GhostMesh->RegisterComponent(); Keep.Add(GhostMesh);
		GhostMID = GhostMesh->CreateDynamicMaterialInstance(0);
		AnimWalk = Load<UAnimSequence>(TEXT("/Game/Models/Ghost/ghostwalk.ghostwalk"));
		AnimIdle = Load<UAnimSequence>(TEXT("/Game/Models/Ghost/ghostidle.ghostidle"));
		GhostMesh->SetVisibility(false);
	}

	// ---- player controller, mouse, UI
	PC = UGameplayStatics::GetPlayerController(this, 0);
	if (PC)
	{
		PC->SetViewTarget(this);
		PC->bShowMouseCursor = true;
		PC->DefaultMouseCursor = EMouseCursor::None;
		PC->CurrentMouseCursor = EMouseCursor::None;
		FInputModeGameAndUI Mode; Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock); Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	if (GEngine && GEngine->GameViewport)
	{
		SAssignNew(UI, SHorrorUI).Director(this);
		GEngine->GameViewport->AddViewportWidgetContent(UI.ToSharedRef(), 10);
	}

	NewGame();
	bStarted = false;
	bLoaded = true;
	Ambience = UGameplayStatics::SpawnSound2D(this, Snd.FindRef(TEXT("ambience")), 0.5f, 1.f, 0.f, nullptr, false, false);
	if (bAuto)
	{
		ShotDir = FPaths::ProjectSavedDir() / TEXT("AutoShots");
		IFileManager::Get().MakeDirectory(*ShotDir, true);
		bTestMouse = true; Mouse = FVector2D::ZeroVector;
		if (GEngine) GEngine->Exec(GetWorld(), TEXT("r.setres 1920x1080w"));
		AutoStep = 0; AutoT = -1;
	}
}

void AHorrorDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UI.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(UI.ToSharedRef());
	UI.Reset();
	Super::EndPlay(Reason);
}

// ======================================================================
bool AHorrorDirector::IsLit(FName Node) const { const FNodeDef* N = Nodes().Find(Node); return N && N->Area == 2 && G.FuseInstalled; }
FString AHorrorDirector::AreaName(FName Node) const { static const TCHAR* N[3] = { TEXT("儲藏室"), TEXT("走廊"), TEXT("書房") }; const FNodeDef* D = Nodes().Find(Node); return D ? N[D->Area] : FString(); }
float AHorrorDirector::DimK() const { const float D = P.FindRef(TEXT("dimAt")) / 100.f; return (D > 0 && G.Battery < D) ? G.Battery / D : 1.f; }
float AHorrorDirector::BeamLevel() const
{
	if (IsLitHere() || !FlashOn || G.Battery <= 0 || Reloading > 0) return 0;
	return (0.35f + 0.65f * DimK()) * Flick;
}

void AHorrorDirector::PlaceCamera(FName Node, EDir Dir)
{
	const FVector2D Pp = Nodes()[Node].Pos;
	CamPos = J(Pp.X, EYE, Pp.Y);
	CamYaw = YawOf(Dir);
}

float AHorrorDirector::FreeDist(FVector2D Pp, FVector2D Dir) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HorrorFree), false);
	const FVector A = J(Pp.X, 1.2f, Pp.Y), B = A + FVector(Dir.X, Dir.Y, 0) * 3000.f;
	return GetWorld()->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Q) ? Hit.Distance / 100.f : 30.f;
}

void AHorrorDirector::SetGhostSpot()
{
	const FVector2D N = Nodes()[G.Node].Pos, Base = DirV(G.Dir);
	TArray<FVector2D> Opts;   // (offset, free distance)
	for (float Off : { 0.f, 0.3f, -0.3f, 0.5f, -0.5f })
	{
		const float Free = FreeDist(N, RotY(Base, Off));
		if (Free >= 2.2f) Opts.Add(FVector2D(Off, Free));
	}
	HasGSpot = Opts.Num() > 0;
	if (HasGSpot) { const FVector2D O = Opts[FMath::RandRange(0, Opts.Num() - 1)]; GSpotOff = O.X; GSpotFree = O.Y; }
}

FVector2D AHorrorDirector::GhostSpotPos(float K) const
{
	static const FBox2D Areas[3] = { FBox2D(FVector2D(-1.6, -0.6), FVector2D(13.6, 0.6)), FBox2D(FVector2D(-1.6, 1.5), FVector2D(1.6, 4.6)), FBox2D(FVector2D(14.5, -2.1), FVector2D(18.6, 2.1)) };
	const FVector2D N = Nodes()[G.Node].Pos;
	FVector2D Out;
	if (!HasGSpot) Out = N - DirV(G.Dir) * 1.5f;
	else
	{
		const FVector2D Dir = RotY(DirV(G.Dir), GSpotOff);
		const float Far = FMath::Min(GSpotFree - 0.45f, 9.f);
		const float Dd = FMath::Lerp(Far, FMath::Min(1.15f, Far), K);
		Out = N + Dir * Dd;
	}
	FVector2D Best = Out; double Bd = 1e18;
	for (const FBox2D& B : Areas)
	{
		const FVector2D C(FMath::Clamp(Out.X, B.Min.X, B.Max.X), FMath::Clamp(Out.Y, B.Min.Y, B.Max.Y));
		const double Dd = (C - Out).SizeSquared();
		if (Dd < Bd) { Bd = Dd; Best = C; }
	}
	return Best;
}

void AHorrorDirector::StartSeg(const FString& From)
{
	Seg = FSeg(); Seg.Active = true; Seg.From = From.IsEmpty() ? AreaName(G.Node) : From; Seg.Start = Time;
}
void AHorrorDirector::EndSeg(const FString& Result, const FString& To)
{
	if (!Seg.Active) return;
	FSegLog E; E.From = Seg.From; E.To = To.IsEmpty() ? AreaName(G.Node) : To; E.Dur = Time - Seg.Start; E.Dark = Seg.Dark; E.Used = Seg.Used; E.MaxGhost = Seg.MaxGhost; E.Result = Result;
	Log.Add(E);
	Seg.Active = false;
}

void AHorrorDirector::NewGame()
{
	G = FProgress(); Stats = FStats(); Log.Reset();
	FlashOn = true; Warm = 0; Beam = true; Flick = 1; FlickT = 0; Ghost = 0; Adapt = 0; Reloading = 0; LowWarned = false;
	GhostVanish = 0; bOver = false; bWin = false; Dying = 0; ScareT = 0; ScareBig = false; bPaused = false; Time = 0; Fade = 0; EndDelay = -1;
	Tr = FTrans(); bNote = bLock = bPanel = false; EndTitle.Empty();
	PlaceCamera(G.Node, G.Dir);
	SetGhostSpot(); SaveCheckpoint(); StartSeg();
	ApplyWorldState(true);
	SetMsg(TEXT("移動滑鼠照亮四周。找找看有什麼用得上的東西。"), 5);
}

void AHorrorDirector::StartGame()
{
	if (bStarted) return;
	NewGame();
	bStarted = true;
	if (!Drone) Drone = UGameplayStatics::SpawnSound2D(this, Snd.FindRef(TEXT("drone")), 0.001f, 1.f, 0.f, nullptr, false, false);
}

void AHorrorDirector::Respawn()
{
	G = CP;
	G.Battery = FMath::Max(CP.Battery, P[TEXT("respawnFloor")] / 100.f);
	Ghost = 0; Adapt = 0; Warm = 0; Reloading = 0; Tr = FTrans(); bOver = false; bWin = false; Dying = 0; ScareT = 0; bPaused = false; LowWarned = false; GhostVanish = 0; Fade = 0; EndDelay = -1;
	bPanel = false; EndTitle.Empty();
	FlashOn = !IsLit(G.Node);
	PlaceCamera(G.Node, G.Dir);
	SetGhostSpot();
	if (IsLit(G.Node)) Seg.Active = false; else StartSeg();
	ApplyWorldState(true);
	SetMsg(IsLit(G.Node) ? TEXT("回到有燈的房間。") : TEXT("從存檔點重來。"));
}

void AHorrorDirector::EnterNode(FName Node, EDir Dir)
{
	const FName Prev = G.Node; const bool bWasLit = IsLit(Prev);
	G.Node = Node; G.Dir = Dir;
	SetGhostSpot();
	const bool bNowLit = IsLit(Node);
	if (!bWasLit && bNowLit) OnEnterLit();
	if (bWasLit && !bNowLit) OnLeaveLit(AreaName(Prev));
}
void AHorrorDirector::OnEnterLit(const FString& Text)
{
	FlashOn = false; Warm = 0; Ghost = 0; Adapt = 0;
	EndSeg(TEXT("抵達亮處"));
	SaveCheckpoint();
	SetMsg(Text.IsEmpty() ? TEXT("有燈的房間。這裡很安全。（已存檔）") : Text);
}
void AHorrorDirector::OnLeaveLit(const FString& From) { StartSeg(From); SetMsg(TEXT("一片漆黑。按 F 打開手電筒。")); }

void AHorrorDirector::Turn(TCHAR Side)
{
	if (Tr.Active || Blocked()) return;
	const EDir Nd = Side == 'L' ? LeftOf(G.Dir) : Side == 'R' ? RightOf(G.Dir) : BackOf(G.Dir);
	Tr = FTrans(); Tr.Active = true; Tr.Move = false;
	Tr.Y0 = CamYaw; Tr.Y1 = Side == 'L' ? CamYaw - 90.f : Side == 'R' ? CamYaw + 90.f : CamYaw - 180.f;
	Tr.Dur = P[TEXT("turnSec")] * (Side == 'B' ? 1.5f : 1.f); Tr.NewDir = Nd;
	Stats.Moves++;
	Sfx(TEXT("footsteps"), 0.12f, 1.4f, nullptr, false, 0.1f, 0.35f);
}

void AHorrorDirector::Go(const FString& K)
{
	const FLinkDef* Lk = Links().Find(K);
	if (!Lk || Tr.Active || Blocked()) return;
	FString NodeS, DirS; K.Split(TEXT("."), &NodeS, &DirS);
	if (FName(*NodeS) != G.Node || DirS.IsEmpty()) return;
	const FVector2D A = Nodes()[G.Node].Pos, B = Nodes()[Lk->To].Pos;
	const float Dist = (B - A).Size();
	Tr = FTrans(); Tr.Active = true; Tr.Move = true;
	Tr.Dur = FMath::Max(0.3f, Dist / P[TEXT("walkSpeed")]);
	Tr.A = A; Tr.B = B; Tr.Y0 = CamYaw; Tr.YT = NearestYaw(YawOf(CharDir(DirS[0])), CamYaw); Tr.Y1 = NearestYaw(YawOf(Lk->Face), Tr.YT);
	Tr.Target = Lk->To; Tr.Face = Lk->Face; Tr.Door = Lk->Door;
	Stats.Moves++;
	Sfx(TEXT("footsteps"), 0.55f, FMath::Clamp(P[TEXT("walkSpeed")] / 3.2f, 0.8f, 1.5f));
	if (Lk->Door) { const FVector Mid = J((A.X + B.X) / 2, 1.2f, (A.Y + B.Y) / 2); Sfx(TEXT("door_creak"), 0.35f, 1, &Mid); }
}

void AHorrorDirector::TickTransition(float Dt)
{
	if (!Tr.Active) return;
	Tr.T += Dt;
	const float U = FMath::Clamp(Tr.T / Tr.Dur, 0.f, 1.f);
	if (!Tr.Move)
	{
		CamYaw = FMath::Lerp(Tr.Y0, Tr.Y1, Smooth(U));
		if (!Tr.Switched && U >= 0.5f) { Tr.Switched = true; G.Dir = Tr.NewDir; SetGhostSpot(); }
	}
	else
	{
		const float In = Smooth(U / 0.25f), Out = Smooth((U - 0.6f) / 0.4f);
		CamYaw = FMath::Lerp(FMath::Lerp(Tr.Y0, Tr.YT, In), Tr.Y1, Out);
		const float Mu = Smooth(FMath::Clamp((U - 0.08f) / 0.92f, 0.f, 1.f));
		const FVector2D Pp = FMath::Lerp(Tr.A, Tr.B, Mu);
		CamPos = J(Pp.X, EYE, Pp.Y);
		Bob += Dt * P[TEXT("walkSpeed")] * 2.2f;
		if (!Tr.Switched && U >= 0.5f) { Tr.Switched = true; EnterNode(Tr.Target, Tr.Face); }
	}
	if (U >= 1.f)
	{
		if (Tr.Move) CamPos = J(Tr.B.X, EYE, Tr.B.Y);
		CamYaw = Tr.Y1;
		Tr.Active = false;
	}
}

void AHorrorDirector::ToggleFlash()
{
	if (bOver || Dying > 0) return;
	if (IsLitHere()) { SetMsg(TEXT("這裡有燈，不需要手電筒。")); return; }
	if (Reloading > 0) return;
	if (FlashOn) { FlashOn = false; Warm = 0; Sfx(TEXT("flash_click"), 0.6f); Stats.Toggles++; return; }
	if (G.Battery <= 0) { Sfx(TEXT("flash_click"), 0.5f); SetMsg(G.Spares > 0 ? TEXT("沒電了。按 R 換電池。") : TEXT("沒電了，也沒有備用電池……")); return; }
	const float Cost = FMath::Min(P[TEXT("switchOnCost")], G.Battery * P[TEXT("batterySec")]);
	G.Battery = FMath::Max(0.f, G.Battery - Cost / P[TEXT("batterySec")]);
	Stats.Used += Cost; if (Seg.Active) Seg.Used += Cost;
	FlashOn = true; Warm = P[TEXT("startupDelay")]; FlickT = 0;
	Sfx(TEXT("flash_click"), 0.7f); Stats.Toggles++;
	if (Warm <= 0) { Warm = 0; OnBeamStable(); }
}

void AHorrorDirector::OnBeamStable()
{
	if (!IsLitHere() && Ghost >= SCARE_AT)
	{
		ScareT = 0.7f; ScareBig = false; Stats.Scares++;
		Sfx(TEXT("jumpscare"), 0.85f);
		Ghost = FMath::Max(0.f, Ghost - P[TEXT("scareKnock")] / 100.f);
		GhostVanish = 2.5f;
		Shake = 1;
	}
}

void AHorrorDirector::StartReload()
{
	if (bOver || Dying > 0 || Reloading > 0) return;
	if (G.Spares <= 0) { Sfx(TEXT("flash_click"), 0.3f, 0.6f); SetMsg(TEXT("沒有備用電池。")); return; }
	if (G.Battery > 0.98f) { SetMsg(TEXT("電池還是滿的。")); return; }
	Reloading = FMath::Max(0.01f, P[TEXT("reloadSec")]); FlashOn = false; Warm = 0;
	Sfx(TEXT("reload"), 0.8f, FMath::Clamp(2.5f / FMath::Max(0.5f, P[TEXT("reloadSec")]), 0.7f, 1.6f));
	SetMsg(TEXT("摸黑換電池……"), P[TEXT("reloadSec")] + 0.5f);
	Stats.Reloads++;
}

void AHorrorDirector::PickNote(int32 Id)
{
	if (IsLitHere()) ReadNote(Id);
	else SetMsg(TEXT("撿起一張紙條。太暗了，回到有燈的地方再讀。"));
}
void AHorrorDirector::ReadNote(int32 Id)
{
	if (!IsLitHere()) { SetMsg(TEXT("太暗了，看不清楚。回到有燈的地方再讀。")); return; }
	NoteTitle = NoteTitles[Id]; NoteBody = NoteBodies[Id]; bNote = true;
}
void AHorrorDirector::InstallFuse()
{
	if (G.FuseInstalled) { SetMsg(TEXT("燈亮著。")); return; }
	if (!G.InvFuse) { Sfx(TEXT("flash_click"), 0.3f, 0.6f); SetMsg(TEXT("保險絲盒裡少了一個保險絲。")); return; }
	G.InvFuse = false; G.FuseInstalled = true;
	const FVector Pos = J(18.8f, 1.5f, 0.6f);
	Sfx(TEXT("power_on"), 0.9f, 1, &Pos);
	LampFlicker = 1.3f;
	ApplyWorldState(false);
	OnEnterLit(TEXT("裝上保險絲，燈亮了。這裡很安全。（已存檔）"));
}
void AHorrorDirector::OpenLock() { LockDigits[0] = LockDigits[1] = LockDigits[2] = 0; LockMsg.Empty(); bLock = true; }
void AHorrorDirector::TryLock()
{
	if (LockDigits[0] == LockCode[0] && LockDigits[1] == LockCode[1] && LockDigits[2] == LockCode[2])
	{
		G.DrawerOpen = true; G.InvKey = true; Sfx(TEXT("unlock"), 0.9f); bLock = false;
		SetMsg(TEXT("喀。抽屜打開了，裡面有一把鑰匙。"));
		ApplyWorldState(false);
	}
	else { Sfx(TEXT("flash_click"), 0.3f, 0.6f); LockMsg = TEXT("轉不開。"); }
}
void AHorrorDirector::Caught()
{
	if (Dying > 0 || bOver) return;
	Dying = 1.6f; ScareT = 1.6f; ScareBig = true;
	Sfx(TEXT("jumpscare"), 1); Stats.Deaths++;
	Shake = 1.4f;
	EndSeg(TEXT("被抓到"));
	bLock = false;
}
void AHorrorDirector::Escape()
{
	EndSeg(TEXT("逃出"), TEXT("大門"));
	bOver = true; bWin = true; Sfx(TEXT("escape"), 0.9f);
	const FVector Pos = J(-2, 1.2f, 0);
	Sfx(TEXT("door_creak"), 0.7f, 1, &Pos);
	EndDelay = 0.9f;
}
void AHorrorDirector::ShowEnd(bool bWinIn)
{
	bWin = bWinIn; bOver = true;
	EndTitle = bWin ? TEXT("你逃出去了") : TEXT("它抓到你了");
	EndSub = bWin ? TEXT("門外的空氣很冷。你沒有回頭。") : TEXT("光熄滅的那一刻，它就在你身後。");
}

void AHorrorDirector::ApplyWorldState(bool bSnap)
{
	if (!Item.BatA || !Lamp) return;
	Item.BatA->SetVisibility(P[TEXT("spares")] >= 1 && !G.BatA, true);
	Item.BatB->SetVisibility(P[TEXT("spares")] >= 2 && !G.BatB, true);
	Item.Note1->SetVisibility(!G.Note1, true);
	Item.Note2->SetVisibility(!G.Note2, true);
	Item.Fuse->SetVisibility(!G.Fuse, true);
	Item.FuseInBox->SetVisibility(G.FuseInstalled, true);
	Item.Drawer->SetRelativeLocation(Item.DrawerBase + FVector(0, G.DrawerOpen ? 22.f : 0.f, 0));
	const bool bOn = G.FuseInstalled;
	if (bSnap || !bOn)
	{
		Lamp->SetIntensity(bOn ? L(TEXT("LampLm")) : 0.f);
		if (StudyLamp.BulbMID) StudyLamp.BulbMID->SetScalarParameterValue(TEXT("EmissiveStr"), bOn ? L(TEXT("BulbEm")) : 0.f);
	}
	SetHum(bOn);
}

void AHorrorDirector::TogglePanel() { if (!bStarted) return; bPanel = !bPanel; }

// ======================================================================
void AHorrorDirector::Tick(float DtRaw)
{
	Super::Tick(DtRaw);
	const float Dt = FMath::Min(DtRaw, 0.05f);
	TitleTime += Dt;
	HandleInput();
	if (bAutoPlay) AutoPlayTick(Dt); else if (bAuto) AutoTick(Dt);
	if (!bFreeze) UpdateLogic(Dt);
	if (EndDelay > 0) { EndDelay -= Dt; Fade = FMath::Min(1.f, Fade + Dt * 1.5f); if (EndDelay <= 0) ShowEnd(true); }
	Visuals(Dt);
	for (int32 i = Timed.Num() - 1; i >= 0; --i)
	{
		UAudioComponent* C = Timed[i].C.Get();
		if (!C) { Timed.RemoveAt(i); continue; }
		if (Time >= Timed[i].StopAt) { C->FadeOut(0.08f, 0.f); Timed.RemoveAt(i); }
	}
}

void AHorrorDirector::HandleInput()
{
	if (!PC) return;
	int32 VX = 0, VY = 0; PC->GetViewportSize(VX, VY);
	float MX, MY;
	if (!bTestMouse && VX > 0 && VY > 0 && PC->GetMousePosition(MX, MY)) Mouse = FVector2D(MX / VX * 2.f - 1.f, -(MY / VY * 2.f - 1.f));
	if (bAuto) return;
	auto Pressed = [this](const FKey& K) { return PC->WasInputKeyJustPressed(K); };
	bMouseHeld = PC->IsInputKeyDown(EKeys::LeftMouseButton);
	bool bClickUsed = false;
	if (UI.IsValid())
	{
		if (Pressed(EKeys::LeftMouseButton)) bClickUsed = UI->Click(MouseUV());
		if (bMouseHeld) UI->Drag(MouseUV()); else UI->EndDrag();
	}
	if (!bStarted) { if (Pressed(EKeys::Enter)) StartGame(); return; }
	if (Pressed(EKeys::Tab)) TogglePanel();
	if (Pressed(EKeys::H)) bHud = !bHud;
	if (Pressed(EKeys::Escape))
	{
		if (bNote) CloseNote(); else if (bLock) CloseLock(); else if (bPanel) TogglePanel(); else if (!bOver && Dying <= 0) bPaused = !bPaused;
	}
	if (bLock)
	{
		for (int32 i = 0; i < 10; ++i)
		{
			static const FKey Digits[10] = { EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
			if (Pressed(Digits[i])) { LockDigits[0] = LockDigits[1]; LockDigits[1] = LockDigits[2]; LockDigits[2] = i; }
		}
		if (Pressed(EKeys::Enter)) TryLock();
	}
	if (bNote && Pressed(EKeys::Enter)) CloseNote();
	if (Blocked()) return;
	if (Pressed(EKeys::F) || Pressed(EKeys::SpaceBar) || Pressed(EKeys::RightMouseButton)) ToggleFlash();
	if (Pressed(EKeys::R)) StartReload();
	if (!Tr.Active)
	{
		if (Pressed(EKeys::Left) || Pressed(EKeys::A)) Turn('L');
		else if (Pressed(EKeys::Right) || Pressed(EKeys::D)) Turn('R');
		else if (Pressed(EKeys::Down) || Pressed(EKeys::S)) Turn('B');
		else if (Pressed(EKeys::Up) || Pressed(EKeys::W)) { const FString K = Key(G.Node, G.Dir); if (Links().Contains(K)) Go(K); }
	}
	if (!bClickUsed && Pressed(EKeys::LeftMouseButton)) OnClick();
}

void AHorrorDirector::OnClick()
{
	if (Blocked() || Tr.Active) return;
	if (HoverIdx >= 0 && Hots.IsValidIndex(HoverIdx))
	{
		const FHot& H = Hots[HoverIdx];
		if (H.Nav.Num()) { if (const FString* K = H.Nav.Find(G.Node)) Go(*K); return; }
		if (CanSee()) { if (H.Act) { TFunction<void()> Fn = H.Act; Fn(); } return; }
	}
	if (NavZone == 1) { Turn('L'); return; }
	if (NavZone == 2) { Turn('R'); return; }
	if (NavZone == 3 && bFwd) { Go(Key(G.Node, G.Dir)); return; }
	if (!CanSee()) SetMsg(TEXT("太暗了，什麼都看不見。"), 1.6f);
}

bool AHorrorDirector::HotUsable(const FHot& H) const
{
	if (H.From.Num() && !H.From.Contains(G.Node)) return false;
	if (H.Show && !H.Show()) return false;
	if (H.Nav.Num() && !H.Nav.Contains(G.Node)) return false;
	return true;
}

void AHorrorDirector::UpdateLogic(float Dt)
{
	if (!bStarted || bPaused || bPanel || bNote) return;
	if (Dying > 0)
	{
		Dying -= Dt; ScareT = FMath::Max(0.f, Dying);
		if (Dying <= 0) { Dying = 0; ShowEnd(false); }
		return;
	}
	if (bOver) return;
	if (ScareT > 0) ScareT = FMath::Max(0.f, ScareT - Dt);
	if (GhostVanish > 0) GhostVanish -= Dt;
	Time += Dt; Stats.Total += Dt;
	if (MsgT > 0) MsgT -= Dt;
	TickTransition(Dt);
	const bool bLit = IsLitHere();
	if (Reloading > 0)
	{
		Reloading -= Dt;
		if (Reloading <= 0) { Reloading = 0; G.Battery = 1; G.Spares--; LowWarned = false; Sfx(TEXT("flash_click"), 0.4f); SetMsg(TEXT("換好電池了。按 F 打開手電筒。")); }
	}
	bool bBeam = false;
	const float BatSec = P[TEXT("batterySec")];
	if (!bLit && FlashOn && Reloading <= 0 && G.Battery > 0)
	{
		G.Battery -= Dt / BatSec; Stats.Used += Dt; if (Seg.Active) Seg.Used += Dt;
		if (Warm > 0) { Warm -= Dt; if (Warm <= 0) { Warm = 0; bBeam = true; OnBeamStable(); } }
		else bBeam = true;
		if (G.Battery <= 0)
		{
			G.Battery = 0; FlashOn = false; bBeam = false; Sfx(TEXT("flash_click"), 0.5f);
			SetMsg(G.Spares > 0 ? TEXT("手電筒沒電了！按 R 換電池。") : TEXT("手電筒沒電了……沒有備用電池了。"));
		}
		else if (!LowWarned && G.Battery < P[TEXT("dimAt")] / 100.f) { LowWarned = true; if (G.Spares > 0) SetMsg(TEXT("光越來越暗了……（R 換電池）")); }
	}
	Beam = bBeam;
	const bool bEmitting = !bLit && FlashOn && G.Battery > 0 && Reloading <= 0;
	const float Rise = P[TEXT("ghostRiseSec")];
	if (bLit) { Ghost = 0; Adapt = 0; }
	else
	{
		if (!bBeam) { Ghost += Dt / Rise; Stats.Dark += Dt; if (Seg.Active) Seg.Dark += Dt; }
		else { Ghost = FMath::Max(0.f, Ghost - Dt / Rise * P[TEXT("ghostDecay")]); Stats.Beam += Dt; }
		Adapt = bEmitting ? 0.f : FMath::Min(1.f, Adapt + Dt / P[TEXT("adaptSec")]);
		if (Seg.Active) Seg.MaxGhost = FMath::Max(Seg.MaxGhost, FMath::Min(1.f, Ghost));
		if (Ghost >= 1) { Ghost = 1; Caught(); return; }
	}
	if (bLock && !bLit && !bBeam) { bLock = false; SetMsg(TEXT("太暗了，看不見密碼鎖。")); }
	FlickT -= Dt;
	if (FlickT <= 0)
	{
		const float Fl = P[TEXT("flickerAt")] / 100.f;
		if (Warm > 0) { Flick = FMath::FRand() < 0.5f ? 0.06f : 0.85f; FlickT = 0.04f + FMath::FRand() * 0.07f; }
		else if (G.Battery < Fl && G.Battery > 0)
		{
			if (FMath::FRand() < 0.4f) { Flick = 0.08f + FMath::FRand() * 0.3f; FlickT = 0.04f + FMath::FRand() * 0.1f; }
			else { Flick = 1; FlickT = 0.08f + FMath::FRand() * 0.4f; }
		}
		else if (bBeam && Ghost > 0.6f && FMath::FRand() < 0.12f) { Flick = 0.45f; FlickT = 0.05f; }
		else { Flick = 1; FlickT = 0.1f; }
	}
	AudioTick(Dt, bLit);
}

// ======================================================================
void AHorrorDirector::Visuals(float Dt)
{
	if (!Cam) return;
	const bool bLit = IsLitHere();
	const bool bMoving = Tr.Active && Tr.Move;
	const float LookK = (Blocked() || Tr.Active) ? 0.f : 1.f;
	LookOff.X = Damp(LookOff.X, Mouse.X * L(TEXT("LookYaw")) * LookK, 3.5f, Dt);
	LookOff.Y = Damp(LookOff.Y, (Mouse.Y * L(TEXT("LookPitch")) - 2.3f) * LookK, 3.5f, Dt);
	const float Fear = bStarted ? Ghost : 0.f;
	const float T = TitleTime;
	const float Breathe = FMath::Sin(T * 1.3f) * 0.4f * (1 + Fear * 2);
	const float BobY = bMoving ? FMath::Abs(FMath::Sin(Bob)) * 4.f - 2.f : 0.f;
	const float BobX = bMoving ? FMath::Sin(Bob) * 1.8f : 0.f;
	Shake = FMath::Max(0.f, Shake - Dt * 1.6f);
	const float Sh = Shake * Shake * 2.0f + Fear * Fear * 0.17f;
	auto Rn = [] { return FMath::FRand() - 0.5f; };
	const FRotator CamRot(LookOff.Y + Rn() * Sh, CamYaw + LookOff.X + Rn() * Sh, BobX * 0.34f + Rn() * Sh * 0.5f);
	const FVector Right = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
	Cam->SetWorldLocationAndRotation(CamPos + FVector(0, 0, Breathe + BobY) + Right * BobX, CamRot);
	Fov = Damp(Fov, L(TEXT("Fov")) - Fear * 6.f + (ScareT > 0 ? 5.f : 0.f), 3.f, Dt);
	Cam->SetFieldOfView(Fov);

	const float ReloadK = Reloading > 0 ? FMath::Sin(FMath::Clamp(1 - Reloading / FMath::Max(0.01f, P[TEXT("reloadSec")]), 0.f, 1.f) * PI) : 0.f;
	const float OffK = (FlashOn || bLit) ? 0.f : 1.f;
	Hand->SetRelativeLocation(FVector(42.f, 25.f + BobX * 0.4f, -25.f - ReloadK * 20.f - OffK * 1.5f + BobY * 0.5f - (bLit ? 14.f : 0.f)));

	// ---- mouse ray, built from the camera we just placed
	int32 VX = 1600, VY = 900; if (PC) PC->GetViewportSize(VX, VY);
	const float Aspect = VY > 0 ? (float)VX / VY : 16.f / 9.f;
	const float TanH = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)), TanV = TanH / Aspect;
	const FRotationMatrix RM(Cam->GetComponentRotation());
	const FVector O = Cam->GetComponentLocation();
	const FVector Dir = (RM.GetScaledAxis(EAxis::X) + RM.GetScaledAxis(EAxis::Y) * (Mouse.X * TanH) + RM.GetScaledAxis(EAxis::Z) * (Mouse.Y * TanV)).GetSafeNormal();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HorrorAim), true);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, O, O + Dir * 3000.f, ECC_Visibility, Q);
	const float SolidT = bHit ? Hit.Distance : 3000.f;
	const FVector Aim = bHit ? FVector(Hit.ImpactPoint) : O + Dir * 1200.f;
	HoverIdx = -1; float BestT = 1e9f;
	if (bStarted && !Blocked() && !Tr.Active)
	{
		for (int32 i = 0; i < Hots.Num(); ++i)
		{
			const FHot& H = Hots[i];
			if (!HotUsable(H)) continue;
			for (const FBox& B : H.Boxes)
			{
				FVector HitLoc, HitN; float HitTime = 0;
				if (FMath::LineExtentBoxIntersection(B, O, O + Dir * 3000.f, FVector::ZeroVector, HitLoc, HitN, HitTime))
				{
					const float Tt = HitTime * 3000.f;
					if (Tt <= SolidT + 35.f && Tt < BestT && (H.Nav.Num() || Tt <= H.MaxDist)) { BestT = Tt; HoverIdx = i; }
				}
			}
		}
	}
	HoverNav = HoverIdx >= 0 && Hots[HoverIdx].Nav.Num() > 0;
	HoverLabel = (HoverIdx >= 0 && (HoverNav || CanSee())) ? Hots[HoverIdx].Label : FString();
	if (HoverNav) { if (const FString* K = Hots[HoverIdx].Nav.Find(G.Node)) if (const FLinkDef* Lk = Links().Find(*K)) HoverLabel = Lk->Label; }
	HoverId = HoverIdx >= 0 ? Hots[HoverIdx].Id : NAME_None;
	const FString FK = Key(G.Node, G.Dir);
	bFwd = Links().Contains(FK);
	FwdLabel = bFwd ? (Links()[FK].Label.IsEmpty() ? FString(TEXT("前進")) : Links()[FK].Label) : FString();
	NavZone = 0;
	if (bStarted && !Blocked() && !Tr.Active && HoverIdx < 0)
	{
		if (Mouse.X < -0.86f && FMath::Abs(Mouse.Y) < 0.6f) NavZone = 1;
		else if (Mouse.X > 0.86f && FMath::Abs(Mouse.Y) < 0.6f) NavZone = 2;
		else if (Mouse.Y < -0.78f && FMath::Abs(Mouse.X) < 0.3f && bFwd) NavZone = 3;
	}
	if (GhostShown && ((ScareT > 0 && !ScareBig) || Dying > 0)) AimSmooth = J(GhostPos.X, 1.4f, GhostPos.Y);   // the beam lands on its face
	else AimSmooth = FMath::Lerp(AimSmooth, Aim, 1.f - FMath::Exp(-Dt * 16.f));

	// ---- flashlight
	const FVector HandPos = Hand->GetComponentLocation();
	FRotator HandRot = (AimSmooth - HandPos).Rotation(); HandRot.Roll = ReloadK * 51.f;
	Hand->SetWorldRotation(HandRot);
	const FVector Lens = HandPos + HandRot.Vector() * 13.5f;
	const float Lvl = BeamLevel();
	const float WarmTint = 1 - DimK();
	Flash->SetLightColor(FLinearColor(1.f, 0.94f - 0.18f * WarmTint, 0.85f - 0.35f * WarmTint));
	const float ScareFl = (ScareT > 0 && !ScareBig) ? (FMath::FRand() < 0.5f ? 1.6f : 0.2f) : 1.f;
	Flash->SetIntensity(L(TEXT("FlashCd")) * (P[TEXT("beamPower")] / 28.f) * Lvl * ScareFl);
	const float Outer = P[TEXT("beamAngle")] * (0.8f + 0.2f * DimK());
	Flash->SetOuterConeAngle(Outer);
	Flash->SetInnerConeAngle(Outer * L(TEXT("FlashInner")));
	Flash->SetWorldLocationAndRotation(Lens, (AimSmooth - Lens).Rotation());
	FlashFar->SetLightColor(Flash->GetLightColor());
	FlashFar->SetIntensity(L(TEXT("FarInt")) * (P[TEXT("beamPower")] / 28.f) * Lvl * ScareFl);
	FlashFar->SetOuterConeAngle(Outer * 1.15f);
	FlashFar->SetInnerConeAngle(Outer * 0.5f);
	FlashFar->SetWorldLocationAndRotation(Lens, (AimSmooth - Lens).Rotation());
	HandLight->SetIntensity(L(TEXT("HandInt")) * (0.35f + 0.65f * FMath::Max(Lvl, bLit ? 1.f : 0.f)));
	if (LensMID) LensMID->SetScalarParameterValue(TEXT("EmissiveStr"), Lvl * 30.f);

	// ---- eyes adapting to the dark
	const bool bEmitting = !bLit && FlashOn && G.Battery > 0 && Reloading <= 0;
	const float Amb = bLit ? 0.0f : bEmitting ? 0.012f : FMath::Max(0.008f, Adapt * P[TEXT("adaptMax")] / 100.f);
	Fill->SetIntensity(L(TEXT("Fill")) * Amb * 220.f);
	const float Exposure = L(TEXT("Exp")) + FMath::Log2(FMath::Max(0.05f, P[TEXT("exposure")])) + (bLit ? L(TEXT("ExpLit")) : Adapt * L(TEXT("ExpAdapt")));

	// ---- study lamp
	if (G.FuseInstalled)
	{
		float K = 1;
		if (LampFlicker > 0) { LampFlicker -= Dt; K = LampFlicker > 0.25f ? (FMath::FRand() < 0.55f ? 0.1f : 1.f) : 1.f; }
		Lamp->SetIntensity(L(TEXT("LampLm")) * K);
		if (StudyLamp.BulbMID) StudyLamp.BulbMID->SetScalarParameterValue(TEXT("EmissiveStr"), L(TEXT("BulbEm")) * K);
	}
	// ---- luminous marks
	const float MarkA = bLit ? 0.f : FMath::Clamp(0.1f + 1.4f * Adapt, 0.f, 1.f) * FMath::Clamp(1 - Lvl * 3, 0.f, 1.f);
	for (UMaterialInstanceDynamic* M : Marks) M->SetScalarParameterValue(TEXT("Intensity"), MarkA * MarkA * L(TEXT("MarkGlow")));
	// ---- glints on items
	const float CosB = FMath::Cos(FMath::DegreesToRadians(Outer * 1.6f));
	const FVector BeamDir = (AimSmooth - Lens).GetSafeNormal();
	for (FGlint& Gl : Glints)
	{
		float A = 0;
		const bool bVis = Gl.Visible ? Gl.Visible() : true;
		const FVector P0 = Gl.Comp->GetComponentLocation();
		if (bVis)
		{
			const bool bInBeam = Lvl > 0.05f && FVector::DotProduct((P0 - Lens).GetSafeNormal(), BeamDir) > CosB && FVector::Dist(P0, Lens) < 500.f;
			if (bLit || bInBeam) A = 0.35f + 0.35f * FMath::Sin(T * 3 + Gl.Phase);
		}
		Gl.Alpha = Damp(Gl.Alpha, A, 6, Dt);
		Gl.MID->SetScalarParameterValue(TEXT("Intensity"), Gl.Alpha * L(TEXT("GlintGlow")));
		const float S = 0.09f + 0.03f * FMath::Sin(T * 2.3f + Gl.Phase);
		Gl.Comp->SetWorldRotation(FRotationMatrix::MakeFromZ(O - P0).Rotator());
		Gl.Comp->SetWorldScale3D(FVector(S));
		Gl.Comp->SetVisibility(Gl.Alpha > 0.01f);
	}

	UpdateGhost(Dt);

	// ---- post processing
	FPostProcessSettings& PP = Cam->PostProcessSettings;
	Cam->PostProcessBlendWeight = 1.f;
	const float Gh = (bLit || !bStarted) ? 0.f : Ghost;
	const float Scare = ScareT > 0 ? (ScareBig ? 1.f : ScareT / 0.7f) : 0.f;
	const float Dark = bEmitting ? 0.f : 1.f;
	PP.bOverride_AutoExposureMethod = true; PP.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true; PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true; PP.AutoExposureBias = Exposure;
	PP.bOverride_BloomIntensity = true; PP.BloomIntensity = L(TEXT("Bloom")) + 0.4f * Scare;
	PP.bOverride_VignetteIntensity = true; PP.VignetteIntensity = 0.5f + 0.5f * Gh + 0.25f * HeartPulse + 0.3f * Scare;
	PP.bOverride_SceneFringeIntensity = true; PP.SceneFringeIntensity = 0.3f + 2.5f * Gh * Gh + 3.f * Scare;
	PP.bOverride_FilmGrainIntensity = true; PP.FilmGrainIntensity = L(TEXT("Grain")) + 0.25f * Adapt * Dark;
	const float Sat = FMath::Clamp(1.f - (bLit ? 0.f : 0.6f * Adapt * Dark) - 0.3f * Gh, 0.f, 1.f);
	PP.bOverride_ColorSaturation = true; PP.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
	PP.bOverride_ColorGain = true; PP.ColorGain = FVector4(1.f + 0.15f * Gh + 0.4f * Scare, 1.f - 0.35f * Gh - 0.3f * Scare, 1.f - 0.3f * Gh - 0.3f * Scare + 0.12f * Adapt * Dark, 1.f);
	PP.bOverride_MotionBlurAmount = true; PP.MotionBlurAmount = 0.35f;
	PP.bOverride_LensFlareIntensity = true; PP.LensFlareIntensity = 0.f;
	PP.bOverride_IndirectLightingIntensity = true; PP.IndirectLightingIntensity = L(TEXT("GI"));
	const float Black = Dying > 0 ? Smooth((1.6f - Dying - 1.0f) / 0.6f) : 0.f;
	if (bOver && !bWin && Dying <= 0) Fade = 0.85f;
	else if (!(EndDelay > 0 || (bOver && bWin))) Fade = Black;
}

// ======================================================================
void AHorrorDirector::UpdateGhost(float Dt)
{
	if (!GhostMesh) return;
	const FVector CamFlat(CamPos.X, CamPos.Y, 0);
	bool bWant = false, bSnap = false;
	FVector2D Target = GhostPos;
	const FVector Fwd2 = FRotator(0, CamYaw + LookOff.X, 0).Vector();
	if (ScareT > 0 && !ScareBig)
	{
		bWant = true; bSnap = true;
		const FVector P0 = CamFlat + Fwd2 * L(TEXT("ScareDist")); Target = FVector2D(P0.X / 100.f, P0.Y / 100.f);
	}
	else if (Dying > 0)
	{
		bWant = true; bSnap = true;
		const float Lunge = Smooth((1.6f - Dying) / 0.35f);
		const FVector2D From = GhostSpotPos(1);
		const FVector P0 = CamFlat + Fwd2 * 42.f;
		Target = FMath::Lerp(From, FVector2D(P0.X / 100.f, P0.Y / 100.f), Lunge);
	}
	else if (bStarted && Ghost > SHOW_GHOST_AT && !Tr.Active && HasGSpot && GhostVanish <= 0 && !IsLitHere())
	{
		bWant = true;
		Target = GhostSpotPos(FMath::Clamp((Ghost - SHOW_GHOST_AT) / (1 - SHOW_GHOST_AT), 0.f, 1.f));
	}
	if (bWant && !GhostShown) { GhostShown = true; GhostOpacity = bSnap ? 1.f : 0.f; GhostPos = Target; }
	if (!bWant && GhostShown) { GhostOpacity -= Dt * 3; if (GhostOpacity <= 0) { GhostShown = false; GhostOpacity = 0; } }
	float Speed = 0;
	if (GhostShown)
	{
		if (bWant)
		{
			GhostOpacity = FMath::Min(1.f, GhostOpacity + Dt * 1.6f);
			if (bSnap) GhostPos = Target;
			else
			{
				const FVector2D Dd = Target - GhostPos; const float Dist = Dd.Size(), Step = FMath::Min(Dist, Dt * 1.1f);
				if (Dist > 0.001f) GhostPos += Dd / Dist * Step;
				Speed = Step / FMath::Max(Dt, 1e-4f);
			}
		}
		GhostRoot->SetWorldLocation(J(GhostPos.X, 0, GhostPos.Y));
		const FVector To = CamPos - GhostRoot->GetComponentLocation();
		GhostRoot->SetWorldRotation(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), 0));
		UAnimSequence* Want = Speed > 0.08f ? AnimWalk : AnimIdle;
		if (Want && Want != AnimCur) { AnimCur = Want; GhostMesh->PlayAnimation(Want, true); }
		GhostMesh->SetPlayRate(AnimCur == AnimWalk ? FMath::Clamp(Speed / 1.1f, 0.4f, 1.3f) : 1.f);
		if (GhostMID)
		{
			GhostMID->SetScalarParameterValue(TEXT("Fade"), GhostOpacity);
			GhostMID->SetScalarParameterValue(TEXT("Emissive"), (0.03f + 0.14f * Adapt + (Dying > 0 ? 0.5f : 0.f)) * L(TEXT("GhostEm")));
		}
	}
	GhostMesh->SetVisibility(GhostShown);
	if (GhostShown) GhostEar->SetWorldLocation(J(GhostPos.X, 1.45f, GhostPos.Y));
	else { const FVector2D Sp = GhostSpotPos(0); GhostEar->SetWorldLocation(J(Sp.X, 1.45f, Sp.Y)); }
}

// ======================================================================
UAudioComponent* AHorrorDirector::Sfx(const FString& Name, float Vol, float Rate, const FVector* Pos, bool bFollowGhost, float Offset, float Dur)
{
	USoundBase* S = Snd.FindRef(Name);
	if (!S || bAuto) return nullptr;
	UAudioComponent* C = nullptr;
	if (bFollowGhost) C = UGameplayStatics::SpawnSoundAttached(S, GhostEar, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, Vol, Rate, Offset, Atten);
	else if (Pos) C = UGameplayStatics::SpawnSoundAtLocation(this, S, *Pos, FRotator::ZeroRotator, Vol, Rate, Offset, Atten);
	else C = UGameplayStatics::SpawnSound2D(this, S, Vol, Rate, Offset);
	if (C && Dur > 0) Timed.Add({ C, Time + Dur });
	return C;
}

void AHorrorDirector::SetHum(bool bOn)
{
	if (bOn && !Hum && !bAuto) Hum = UGameplayStatics::SpawnSoundAtLocation(this, Snd.FindRef(TEXT("light_hum")), J(16.5f, 2.1f, 0), FRotator::ZeroRotator, 0.35f, 1.f, 0.f, Atten, nullptr, false);
	if (!bOn && Hum) { Hum->Stop(); Hum = nullptr; }
}

void AHorrorDirector::AudioTick(float Dt, bool bLit)
{
	const float Gg = Ghost;
	if (Gg > 0.3f) { TBreath -= Dt; if (TBreath <= 0) { const float K = (Gg - 0.3f) / 0.7f; Sfx(TEXT("ghost_breath"), 0.25f + 0.9f * K, 0.95f + 0.1f * FMath::FRand(), nullptr, true); TBreath = FMath::Lerp(4.2f, 2.0f, K); } } else TBreath = 0.5f;
	if (Gg > SHOW_GHOST_AT) { TStep -= Dt; if (TStep <= 0) { const float K = (Gg - SHOW_GHOST_AT) / (1 - SHOW_GHOST_AT); Sfx(TEXT("ghost_steps"), 0.3f + 0.8f * K, 0.9f + 0.25f * K, nullptr, true, 0, 1.6f); TStep = FMath::Lerp(2.6f, 1.1f, K); } } else TStep = 0.3f;
	if (Gg > 0.45f) { THeart -= Dt; if (THeart <= 0) { const float K = (Gg - 0.45f) / 0.55f; Sfx(TEXT("heartbeat"), 0.3f + 0.7f * K, 1 + 0.25f * K); THeart = FMath::Lerp(0.95f, 0.42f, K); HeartPulse = 1; } } else THeart = 0.2f;
	HeartPulse = FMath::Max(0.f, HeartPulse - Dt * 3);
	if (Drone) Drone->SetVolumeMultiplier(FMath::Max(0.001f, bLit ? 0.f : 0.9f * Gg * Gg));
}

// ======================================================================
FString AHorrorDirector::ReportText(bool bWithParams) const
{
	const float BatSec = FMath::Max(1.f, P.FindRef(TEXT("batterySec")));
	FString S;
	S += TEXT("■ 總計\n");
	S += FString::Printf(TEXT("遊戲時間 %.1f 秒｜在黑暗中 %.1f 秒｜開著手電筒 %.1f 秒\n"), Stats.Total, Stats.Dark, Stats.Beam);
	S += FString::Printf(TEXT("耗電 %.1f 秒（約 %.2f 顆電池）｜換電池 %d 次｜移動與轉向 %d 次\n"), Stats.Used, Stats.Used / BatSec, Stats.Reloads, Stats.Moves);
	S += FString::Printf(TEXT("開關手電筒 %d 次｜開燈嚇退鬼 %d 次｜被抓 %d 次\n"), Stats.Toggles, Stats.Scares, Stats.Deaths);
	S += TEXT("■ 每一段黑暗路程\n");
	if (!Log.Num()) S += TEXT("（還沒有紀錄）\n");
	for (int32 i = 0; i < Log.Num(); ++i)
	{
		const FSegLog& E = Log[i];
		S += FString::Printf(TEXT("#%d %s → %s｜%.1f 秒｜黑暗 %.1f 秒｜耗電 %.1f 秒｜鬼最高 %d%%｜%s\n"), i + 1, *E.From, *E.To, E.Dur, E.Dark, E.Used, FMath::RoundToInt(E.MaxGhost * 100), *E.Result);
	}
	if (bWithParams)
	{
		S += TEXT("■ 參數\n");
		for (const FParamDef& D : ParamDefs()) S += FString::Printf(TEXT("%s：%g %s\n"), D.Label, P.FindRef(D.Key), D.Unit);
	}
	return S;
}

FString AHorrorDirector::DebugText() const
{
	return FString::Printf(TEXT("位置 %s %c｜電量 %d%%｜備用 %d｜鬼 %d%%｜適應 %d%%｜手電筒 %s%s｜時間 %.1f 秒"),
		*G.Node.ToString(), DirChar(G.Dir), FMath::RoundToInt(G.Battery * 100), G.Spares, FMath::RoundToInt(Ghost * 100), FMath::RoundToInt(Adapt * 100),
		FlashOn ? TEXT("開") : TEXT("關"), Warm > 0 ? TEXT("（啟動中）") : TEXT(""), Time);
}

void AHorrorDirector::CopyReport() { FPlatformApplicationMisc::ClipboardCopy(*ReportText(true)); }
void AHorrorDirector::QuitGame() { UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); }

// ======================================================================
// Automated screenshot test (-autotest): walks through key views and saves PNGs to Saved/AutoShots.
void AHorrorDirector::TestView(FName Node, EDir Dir)
{
	G.Node = Node; G.Dir = Dir; Tr = FTrans();
	PlaceCamera(Node, Dir); SetGhostSpot();
	GhostShown = false; GhostOpacity = 0;
}

void AHorrorDirector::AutoTick(float Dt)
{
	struct FStep { const TCHAR* Name; float Wait; TFunction<void(AHorrorDirector*)> Setup; };
	static TArray<FStep> Steps = {
		{ TEXT("00_title"), 3.0f, [](AHorrorDirector* D) {} },
		{ TEXT("01_storage_S"), 3.0f, [](AHorrorDirector* D) { D->StartGame(); D->bFreeze = true; D->FlashOn = true; D->Beam = true; D->TestView(TEXT("S"), EDir::S); D->Mouse = FVector2D(0.1, -0.1); } },
		{ TEXT("02_storage_E"), 2.0f, [](AHorrorDirector* D) { D->TestView(TEXT("S"), EDir::E); D->Mouse = FVector2D(0.05, -0.35); } },
		{ TEXT("03_storage_W"), 2.0f, [](AHorrorDirector* D) { D->TestView(TEXT("S"), EDir::W); D->Mouse = FVector2D(-0.1, -0.3); } },
		{ TEXT("04_storage_N"), 2.0f, [](AHorrorDirector* D) { D->TestView(TEXT("S"), EDir::N); D->Mouse = FVector2D(0.2, 0.0); } },
		{ TEXT("05_hall_A_E"), 2.5f, [](AHorrorDirector* D) { D->TestView(TEXT("A"), EDir::E); D->Mouse = FVector2D(0.0, 0.0); } },
		{ TEXT("06_hall_A_N_dark"), 3.0f, [](AHorrorDirector* D) { D->TestView(TEXT("A"), EDir::N); D->FlashOn = false; D->Beam = false; D->Adapt = 0.9f; D->Mouse = FVector2D(0.2, 0.1); } },
		{ TEXT("07_hall_A_W_exit"), 2.0f, [](AHorrorDirector* D) { D->TestView(TEXT("A"), EDir::W); D->FlashOn = true; D->Beam = true; D->Adapt = 0; D->Mouse = FVector2D(0.0, -0.1); } },
		{ TEXT("08_hall_B_E_ghost"), 3.0f, [](AHorrorDirector* D) { D->TestView(TEXT("B"), EDir::E); D->HasGSpot = true; D->GSpotOff = 0.1f; D->GSpotFree = 8.f; D->Ghost = 0.85f; D->Mouse = FVector2D(0.05, -0.05); } },
		{ TEXT("08b_hall_B_E_beam"), 2.5f, [](AHorrorDirector* D) { D->Ghost = 0; D->TestView(TEXT("B"), EDir::E); D->Mouse = FVector2D(0.0, -0.05); } },
		{ TEXT("09_study_T_E_fusebox"), 2.5f, [](AHorrorDirector* D) { D->Ghost = 0; D->TestView(TEXT("T"), EDir::E); D->Mouse = FVector2D(0.0, 0.0); } },
		{ TEXT("10_study_lit_N_desk"), 3.5f, [](AHorrorDirector* D) { D->G.FuseInstalled = true; D->ApplyWorldState(true); D->TestView(TEXT("T"), EDir::N); D->Mouse = FVector2D(0.0, -0.3); } },
		{ TEXT("11_study_lit_W"), 2.5f, [](AHorrorDirector* D) { D->TestView(TEXT("T"), EDir::W); D->Mouse = FVector2D(-0.3, 0.1); } },
		{ TEXT("12_study_lit_S"), 2.5f, [](AHorrorDirector* D) { D->TestView(TEXT("T"), EDir::S); D->Mouse = FVector2D(0.2, 0.0); } },
		{ TEXT("13_hall_C_W_dark"), 2.5f, [](AHorrorDirector* D) { D->TestView(TEXT("C"), EDir::W); D->FlashOn = false; D->Beam = false; D->Adapt = 0.6f; D->Mouse = FVector2D(0, 0); } },
		{ TEXT("14_note_ui"), 2.0f, [](AHorrorDirector* D) { D->TestView(TEXT("T"), EDir::N); D->FlashOn = true; D->Adapt = 0; D->ReadNote(2); } },
		{ TEXT("15_lock_ui"), 2.0f, [](AHorrorDirector* D) { D->bNote = false; D->OpenLock(); D->LockDigits[0] = 4; } },
		{ TEXT("16_jumpscare"), 0.35f, [](AHorrorDirector* D) { D->bLock = false; D->G.FuseInstalled = false; D->ApplyWorldState(true); D->TestView(TEXT("B"), EDir::W); D->FlashOn = true; D->Beam = true; D->Ghost = 0.8f; D->ScareT = 0.5f; D->ScareBig = false; D->Shake = 1; } },
		{ TEXT("17_end"), 2.0f, [](AHorrorDirector* D) { D->ScareT = 0; D->Ghost = 0; D->ShowEnd(false); FSegLog E; E.From = TEXT("儲藏室"); E.To = TEXT("書房"); E.Result = TEXT("抵達亮處"); E.Dur = 10.3f; E.Used = 10.3f; E.MaxGhost = 0.2f; D->Log.Add(E); } },
		{ TEXT("18_panel"), 1.5f, [](AHorrorDirector* D) { D->bOver = false; D->EndTitle.Empty(); D->Fade = 0; D->bPanel = true; D->bHud = true; D->TestView(TEXT("A"), EDir::E); } },
	};
	if (AutoStep < 0) return;
	if (AutoStep >= Steps.Num())
	{
		AutoT += Dt;
		if (AutoT > 1.0f) { UE_LOG(LogHorror, Display, TEXT("AUTOTEST done")); AutoStep = -1; QuitGame(); }
		return;
	}
#if WITH_EDITOR
	if (GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
	{
		static float LastLog = 0; LastLog += Dt;
		if (LastLog > 5) { LastLog = 0; UE_LOG(LogHorror, Display, TEXT("AUTOTEST waiting for %d shader jobs"), GShaderCompilingManager->GetNumRemainingJobs()); }
		if (AutoT > 0) AutoT = 0.01f;
		return;
	}
#endif
	FStep& S = Steps[AutoStep];
	if (AutoT < 0)
	{
		S.Setup(this);
		AutoT = 0;
		UE_LOG(LogHorror, Display, TEXT("AUTOTEST step %s"), S.Name);
		return;
	}
	AutoT += Dt;
	if (AutoT >= S.Wait)
	{
		const FString Path = ShotDir / FString(S.Name) + TEXT(".png");
		FScreenshotRequest::RequestScreenshot(Path, true, false);
		UE_LOG(LogHorror, Display, TEXT("AUTOTEST shot %s node=%s hover=%s ghost=%.2f shown=%d gpos=(%.2f,%.2f) lit=%d"), S.Name, *G.Node.ToString(), *HoverId.ToString(), Ghost, GhostShown ? 1 : 0, GhostPos.X, GhostPos.Y, IsLitHere() ? 1 : 0);
		AutoStep++; AutoT = -1;
	}
}

// ======================================================================
// Automated playthrough (-autoplay): drives the real game rules through the whole puzzle chain and checks the state.
bool AHorrorDirector::ActHot(FName Id)
{
	for (const FHot& H : Hots) if (H.Id == Id && H.Act) { TFunction<void()> Fn = H.Act; Fn(); return true; }
	return false;
}

void AHorrorDirector::AutoPlayTick(float Dt)
{
	struct FPStep { const TCHAR* Name; TFunction<void(AHorrorDirector*)> Do; TFunction<bool(AHorrorDirector*)> Check; };
	static TArray<FPStep> Steps = {
		{ TEXT("start"), [](AHorrorDirector* D) { D->StartGame(); }, [](AHorrorDirector* D) { return D->bStarted && D->G.Node == TEXT("S") && D->FlashOn; } },
		{ TEXT("pick battery A"), [](AHorrorDirector* D) { D->ActHot(TEXT("batA")); }, [](AHorrorDirector* D) { return D->G.Spares == 1 && D->G.BatA; } },
		{ TEXT("pick note 1 in the dark"), [](AHorrorDirector* D) { D->ActHot(TEXT("note1")); }, [](AHorrorDirector* D) { return D->G.InvNote1 && !D->bNote; } },
		{ TEXT("pick fuse"), [](AHorrorDirector* D) { D->ActHot(TEXT("fuse")); }, [](AHorrorDirector* D) { return D->G.InvFuse; } },
		{ TEXT("walk S->A"), [](AHorrorDirector* D) { D->Go(TEXT("S.N")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("A") && D->G.Dir == EDir::E; } },
		{ TEXT("walk A->B"), [](AHorrorDirector* D) { D->Go(TEXT("A.E")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("B"); } },
		{ TEXT("walk B->C"), [](AHorrorDirector* D) { D->Go(TEXT("B.E")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("C"); } },
		{ TEXT("walk C->T (study)"), [](AHorrorDirector* D) { D->Go(TEXT("C.E")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("T") && !D->IsLitHere(); } },
		{ TEXT("install fuse"), [](AHorrorDirector* D) { D->ActHot(TEXT("fusebox")); }, [](AHorrorDirector* D) { return D->G.FuseInstalled && D->IsLitHere() && D->CP.FuseInstalled && D->Ghost == 0; } },
		{ TEXT("read note 2"), [](AHorrorDirector* D) { D->ActHot(TEXT("note2")); }, [](AHorrorDirector* D) { return D->bNote && D->NoteTitle == TEXT("紙條（二）"); } },
		{ TEXT("close note"), [](AHorrorDirector* D) { D->CloseNote(); }, [](AHorrorDirector* D) { return !D->bNote; } },
		{ TEXT("wrong code"), [](AHorrorDirector* D) { D->ActHot(TEXT("drawer")); D->LockStep(0, 1); D->TryLock(); }, [](AHorrorDirector* D) { return D->bLock && !D->G.InvKey && D->LockMsg == TEXT("轉不開。"); } },
		{ TEXT("code 4-1-7"), [](AHorrorDirector* D) { D->LockDigits[0] = 4; D->LockDigits[1] = 1; D->LockDigits[2] = 7; D->TryLock(); }, [](AHorrorDirector* D) { return D->G.InvKey && D->G.DrawerOpen && !D->bLock; } },
		{ TEXT("pick battery B"), [](AHorrorDirector* D) { D->ActHot(TEXT("batB")); }, [](AHorrorDirector* D) { return D->G.Spares == 2; } },
		{ TEXT("walk T->C (dark again)"), [](AHorrorDirector* D) { D->Go(TEXT("T.W")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("C") && !D->IsLitHere() && D->Seg.Active; } },
		{ TEXT("flashlight on"), [](AHorrorDirector* D) { if (!D->FlashOn) D->ToggleFlash(); }, [](AHorrorDirector* D) { return D->FlashOn; } },
		{ TEXT("walk C->B"), [](AHorrorDirector* D) { D->Go(TEXT("C.W")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("B"); } },
		{ TEXT("walk B->A"), [](AHorrorDirector* D) { D->Go(TEXT("B.W")); }, [](AHorrorDirector* D) { return D->G.Node == TEXT("A") && D->G.Dir == EDir::W; } },
		{ TEXT("reload"), [](AHorrorDirector* D) { D->G.Battery = 0.5f; D->StartReload(); }, [](AHorrorDirector* D) { return D->Reloading <= 0 && D->G.Battery > 0.99f && D->G.Spares == 1; } },
		{ TEXT("unlock front door"), [](AHorrorDirector* D) { D->ActHot(TEXT("exit")); }, [](AHorrorDirector* D) { return D->bOver && D->bWin && D->EndTitle == TEXT("你逃出去了"); } },
		{ TEXT("new game"), [](AHorrorDirector* D) { D->NewGame(); D->P.Add(TEXT("ghostRiseSec"), 5); }, [](AHorrorDirector* D) { return !D->bOver && D->G.Node == TEXT("S") && D->G.Spares == 0; } },
		{ TEXT("stay in the dark until caught"), [](AHorrorDirector* D) { D->ToggleFlash(); }, [](AHorrorDirector* D) { return D->bOver && !D->bWin && D->EndTitle == TEXT("它抓到你了") && D->Stats.Deaths == 1; } },
		{ TEXT("respawn"), [](AHorrorDirector* D) { D->Respawn(); }, [](AHorrorDirector* D) { return !D->bOver && D->G.Battery >= 0.5f && D->Ghost == 0; } },
		{ TEXT("scare the ghost with light"), [](AHorrorDirector* D) { if (D->FlashOn) D->ToggleFlash(); D->Ghost = 0.75f; D->ToggleFlash(); }, [](AHorrorDirector* D) { return D->Stats.Scares == 1 && D->Ghost < 0.5f; } },
	};
	if (PlayStep < 0) return;
	if (PlayStep >= Steps.Num())
	{
		PlayT += Dt;
		if (PlayT > 0.5f)
		{
			UE_LOG(LogHorror, Display, TEXT("AUTOPLAY %s (%d failed) %s"), PlayFails ? TEXT("FAIL") : TEXT("PASS"), PlayFails, *ReportText(false).Replace(TEXT("\n"), TEXT(" / ")));
			PlayStep = -1; QuitGame();
		}
		return;
	}
	if (Tr.Active || EndDelay > 0 || Dying > 0 || Reloading > 0) return;
	FPStep& S = Steps[PlayStep];
	if (PlayT <= 0) { S.Do(this); PlayT = 0.001f; return; }
	PlayT += Dt;
	if (S.Check(this))
	{
		UE_LOG(LogHorror, Display, TEXT("AUTOPLAY ok   %-26s node=%s battery=%d%% spares=%d ghost=%d%% t=%.1f"), S.Name, *G.Node.ToString(), FMath::RoundToInt(G.Battery * 100), G.Spares, FMath::RoundToInt(Ghost * 100), Time);
		PlayStep++; PlayT = 0;
	}
	else if (PlayT > 12.f)
	{
		UE_LOG(LogHorror, Error, TEXT("AUTOPLAY FAILED %s node=%s msg=%s"), S.Name, *G.Node.ToString(), *Msg);
		PlayFails++; PlayStep++; PlayT = 0;
	}
}
