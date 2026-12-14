#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HorrorDirector.generated.h"

class UCameraComponent; class USpotLightComponent; class UPointLightComponent; class UStaticMeshComponent;
class USkeletalMeshComponent; class UMaterialInstanceDynamic; class UMaterialInterface; class UStaticMesh;
class USoundBase; class UAudioComponent; class USoundAttenuation; class UAnimSequence; class UTexture2D;
class UExponentialHeightFogComponent; class UTextureLightProfile; class APlayerController;
class SHorrorUI; struct FCompositeFont;

enum class EDir : uint8 { N, E, S, W };

struct FParamDef { const TCHAR* Key; const TCHAR* Label; float Min, Max, Step, Def; const TCHAR* Unit; };

struct FProgress
{
	FName Node = TEXT("S"); EDir Dir = EDir::S;
	float Battery = 1.f; int32 Spares = 0;
	bool InvFuse = false, InvNote1 = false, InvNote2 = false, InvKey = false;
	bool BatA = false, BatB = false, Fuse = false, Note1 = false, Note2 = false, FuseInstalled = false, DrawerOpen = false;
};

struct FSegLog { FString From, To, Result; float Dur = 0, Dark = 0, Used = 0, MaxGhost = 0; };
struct FSeg { bool Active = false; FString From; float Start = 0, Dark = 0, Used = 0, MaxGhost = 0; };
struct FStats { float Total = 0, Dark = 0, Beam = 0, Used = 0; int32 Toggles = 0, Deaths = 0, Scares = 0, Reloads = 0, Moves = 0; };

struct FHot
{
	FName Id; FString Label;
	TArray<FName> From;
	TMap<FName, FString> Nav;
	TFunction<bool()> Show;
	TFunction<void()> Act;
	TArray<FBox> Boxes;
	float MaxDist = 460.f;
};

struct FTrans
{
	bool Active = false, Move = false, Switched = false, Door = false;
	float T = 0, Dur = 1, Y0 = 0, Y1 = 0, YT = 0;
	EDir NewDir = EDir::N, Face = EDir::N;
	FVector2D A, B; FName Target;
};

struct FHole { float U0, U1, V0, V1; };
struct FLayer { float V0, V1; UMaterialInterface* M; };
struct FTrim { float V0, V1, D; UMaterialInterface* M; };

struct FGlint { UStaticMeshComponent* Comp = nullptr; UMaterialInstanceDynamic* MID = nullptr; float Phase = 0, Alpha = 0; TFunction<bool()> Visible; };
struct FTimedSound { TWeakObjectPtr<UAudioComponent> C; float StopAt = 0; };
struct FPendant { USceneComponent* G = nullptr; UStaticMeshComponent* Bulb = nullptr; UMaterialInstanceDynamic* BulbMID = nullptr; };
struct FHorrorItems { USceneComponent* BatA = nullptr; USceneComponent* BatB = nullptr; USceneComponent* Note1 = nullptr; USceneComponent* Note2 = nullptr; USceneComponent* Fuse = nullptr; USceneComponent* FuseInBox = nullptr; USceneComponent* Drawer = nullptr; FVector DrawerBase = FVector::ZeroVector; };

UCLASS()
class AHorrorDirector : public AActor
{
	GENERATED_BODY()
public:
	AHorrorDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

	// ---------- state the UI reads ----------
	static const TArray<FParamDef>& ParamDefs();
	TMap<FString, float> P;
	FProgress G;                 // progress (node, inventory, flags)
	FStats Stats; TArray<FSegLog> Log; FSeg Seg;
	bool bStarted = false, bOver = false, bWin = false, bPaused = false, bPanel = false, bNote = false, bLock = false, bHud = false;
	bool FlashOn = true, Beam = true, LowWarned = false, ScareBig = false, bLoaded = false;
	float Warm = 0, Flick = 1, FlickT = 0, Ghost = 0, Adapt = 0, Reloading = 0, GhostVanish = 0, Dying = 0, ScareT = 0;
	float Time = 0, MsgT = 0, TBreath = 0, TStep = 0, THeart = 0, HeartPulse = 0, LampFlicker = 0, Fade = 0, EndDelay = -1;
	FString Msg, NoteTitle, NoteBody, LockMsg, EndTitle, EndSub;
	int32 LockDigits[3] = { 0, 0, 0 };
	FString HoverLabel; FName HoverId; bool HoverNav = false;
	int32 NavZone = 0;           // 1 left, 2 right, 3 forward
	FString FwdLabel; bool bFwd = false;
	float TitleTime = 0;
	FVector2D MouseUV() const { return FVector2D((Mouse.X + 1.f) * 0.5f, (1.f - Mouse.Y) * 0.5f); }   // 0..1, y down
	bool bMouseHeld = false;
	TSharedPtr<const FCompositeFont> FontSans, FontSansMed, FontSerif;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> KeyArt;

	bool IsLit(FName Node) const;
	bool IsLitHere() const { return IsLit(G.Node); }
	bool CanSee() const { return IsLitHere() || Beam; }
	bool Blocked() const { return !bStarted || bPaused || bPanel || bNote || bLock || bOver || Dying > 0; }
	float DimK() const;
	float BeamLevel() const;
	FString AreaName(FName Node) const;
	FString ReportText(bool bWithParams) const;
	FString DebugText() const;

	// ---------- actions the UI calls ----------
	void StartGame();
	void NewGame();
	void Respawn();
	void ToggleFlash();
	void StartReload();
	void Turn(TCHAR Side);
	void Go(const FString& Key);
	void CloseNote() { bNote = false; }
	void CloseLock() { bLock = false; }
	void LockStep(int32 I, int32 D) { LockDigits[I] = (LockDigits[I] + D + 10) % 10; }
	void TryLock();
	void SetPaused(bool b) { bPaused = b; }
	void TogglePanel();
	void SetParam(const FString& K, float V);
	void ResetParams();
	void CopyReport();
	void QuitGame();

private:
	// ---------- assets ----------
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cylinder;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cone;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Plane;
	TMap<FString, UMaterialInterface*> Mat;
	TMap<FString, USoundBase*> Snd;
	UMaterialInterface* MSimple = nullptr; UMaterialInterface* MGlow = nullptr; UMaterialInterface* MGlint = nullptr; UMaterialInterface* MPicture = nullptr;
	USoundAttenuation* Atten = nullptr;
	TMap<FString, float> Look;

	template<class T> T* Load(const FString& Path)
	{
		T* O = LoadObject<T>(nullptr, *Path);
		if (O) Keep.Add(O); else UE_LOG(LogTemp, Warning, TEXT("Missing asset %s"), *Path);
		return O;
	}
	UMaterialInstanceDynamic* Simple(FLinearColor C, float Rough, float Metal = 0, FLinearColor Em = FLinearColor::Black, float EmStr = 0);
	float L(const TCHAR* K) const { const float* V = Look.Find(K); return V ? *V : 0.f; }

	// ---------- world building ----------
	USceneComponent* Root = nullptr;
	USceneComponent* Group(USceneComponent* Parent, float X, float Y, float Z, float YawJsRad);
	UStaticMeshComponent* Mesh(UStaticMesh* M, UMaterialInterface* Mt, USceneComponent* Parent, FVector LocUE, FRotator Rot, FVector Scale, bool bCollide = true, bool bShadow = true);
	UStaticMeshComponent* Box(float W, float H, float D, UMaterialInterface* M, float X, float Y, float Z, USceneComponent* Parent = nullptr, float YawJsRad = 0, bool bCollide = true, bool bShadow = true);
	UStaticMeshComponent* Cyl(float R, float H, UMaterialInterface* M, float X, float Y, float Z, USceneComponent* Parent = nullptr, FRotator Rot = FRotator::ZeroRotator, bool bCollide = false);
	UStaticMeshComponent* Ball(float R, UMaterialInterface* M, float X, float Y, float Z, USceneComponent* Parent = nullptr, bool bShadow = true);
	UStaticMeshComponent* Card(float W, float H, UMaterialInterface* M, USceneComponent* Parent, float X, float Y, float Z, bool bFloor = false);
	USceneComponent* OnWall(FVector2D A, FVector2D B, float U, float V, float Off);
	void AddWall(FVector2D A, FVector2D B, const TArray<FHole>& Holes, const TArray<FLayer>& Lays, const TArray<FTrim>& Trims, float Thick);
	void AddFloor(float X0, float X1, float Z0, float Z1, float Y, UMaterialInterface* M, bool bCeil);
	USceneComponent* MakeDoor(UMaterialInterface* M, USceneComponent* Parent);
	void Casing(float CX, float CZ, bool bAlongX);
	FPendant Pendant(float X, float Z, bool bWorking);
	USceneComponent* PicFrame(UMaterialInterface* M, float W, float H, float X, float Y, float Z, float RotYJs);
	void Crate(float W, float H, float D, float X, float Y, float Z, float YawJs);
	FBox HBox(float W, float H, float D, float X, float Y, float Z) const;
	UStaticMeshComponent* PlaceModel(UStaticMesh* M, float Yaw, float Size, int32 Axis, FVector2D PosJs, float FloorY, FVector& OutSizeM);
	float SurfaceY(float X, float Z, float YFrom, float YTo, float Def) const;
	void AddGlint(USceneComponent* Host, float Up, TFunction<bool()> Vis);
	void BuildWorld();
	void BuildItems();

	TArray<FHot> Hots; int32 HoverIdx = -1;
	void OnClick();
	FHot* AddHot(FHot&& H) { Hots.Add(MoveTemp(H)); return &Hots.Last(); }
	bool HotUsable(const FHot& H) const;
	TArray<FGlint> Glints;
	TArray<UMaterialInstanceDynamic*> Marks;
	FHorrorItems Item;
	UStaticMeshComponent* PortraitComp = nullptr;
	UStaticMeshComponent* ExitSlab = nullptr;

	// ---------- camera, lights ----------
	UCameraComponent* Cam = nullptr;
	USceneComponent* Hand = nullptr;
	UStaticMeshComponent* FlashModel = nullptr;
	UStaticMeshComponent* LensGlow = nullptr; UMaterialInstanceDynamic* LensMID = nullptr;
	USpotLightComponent* Flash = nullptr; USpotLightComponent* FlashFar = nullptr; UPointLightComponent* HandLight = nullptr;
	UPointLightComponent* Fill = nullptr;
	UPointLightComponent* Lamp = nullptr;
	FPendant StudyLamp;
	UExponentialHeightFogComponent* Fog = nullptr;
	FVector CamPos; float CamYaw = 0; FVector2D LookOff = FVector2D::ZeroVector; float Bob = 0, Shake = 0, Fov = 88;
	FVector AimSmooth = FVector(0, 300, 120);
	FVector2D Mouse = FVector2D::ZeroVector;   // NDC (-1..1), y up
	FTrans Tr;

	// ---------- ghost ----------
	USceneComponent* GhostRoot = nullptr;
	USkeletalMeshComponent* GhostMesh = nullptr;
	UMaterialInstanceDynamic* GhostMID = nullptr;
	USceneComponent* GhostEar = nullptr;
	UAnimSequence* AnimWalk = nullptr; UAnimSequence* AnimIdle = nullptr; UAnimSequence* AnimCur = nullptr;
	bool GhostShown = false; float GhostOpacity = 0; FVector2D GhostPos; bool HasGSpot = false; float GSpotOff = 0, GSpotFree = 0;
	void SetGhostSpot();
	FVector2D GhostSpotPos(float K) const;
	float FreeDist(FVector2D P, FVector2D Dir) const;
	void UpdateGhost(float Dt);

	// ---------- audio ----------
	UAudioComponent* Ambience = nullptr; UAudioComponent* Hum = nullptr; UAudioComponent* Drone = nullptr;
	TArray<FTimedSound> Timed;
	UAudioComponent* Sfx(const FString& Name, float Vol = 1, float Rate = 1, const FVector* Pos = nullptr, bool bFollowGhost = false, float Offset = 0, float Dur = 0);
	void AudioTick(float Dt, bool bLit);
	void SetHum(bool bOn);

	// ---------- logic ----------
	FProgress CP;
	void SetMsg(const FString& T, float Dur = 3.2f) { Msg = T; MsgT = Dur; }
	void PlaceCamera(FName Node, EDir Dir);
	void SaveCheckpoint() { CP = G; }
	void StartSeg(const FString& From = FString());
	void EndSeg(const FString& Result, const FString& To = FString());
	void EnterNode(FName Node, EDir Dir);
	void OnEnterLit(const FString& Text = FString());
	void OnLeaveLit(const FString& From);
	void TickTransition(float Dt);
	void OnBeamStable();
	void PickNote(int32 Id);
	void ReadNote(int32 Id);
	void InstallFuse();
	void OpenLock();
	void Caught();
	void Escape();
	void ShowEnd(bool bWinIn);
	void ApplyWorldState(bool bSnap);
	void UpdateLogic(float Dt);
	void Visuals(float Dt);
	void HandleInput();
	void LoadParams(); void SaveParams();
	void LoadLook();

	APlayerController* PC = nullptr;
	TSharedPtr<SHorrorUI> UI;

	// ---------- automated screenshot test ----------
	bool bAuto = false, bFreeze = false, bTestMouse = false, bAutoPlay = false;
	int32 PlayStep = 0; float PlayT = 0; int32 PlayFails = 0;
	void AutoPlayTick(float Dt);
	bool ActHot(FName Id);
	int32 AutoStep = -1; float AutoT = 0;
	FString ShotDir;
	void AutoTick(float Dt);
	void TestView(FName Node, EDir Dir);
};
