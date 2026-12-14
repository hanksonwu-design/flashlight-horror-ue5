// World building: walls, doors, furniture, Tripo models, items and hotspots.
// Coordinates are written like the web version (meters, x east, y up, z south) and converted by J().
#include "HorrorDirector.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CollisionQueryParams.h"

static FVector J(double X, double Y, double Z) { return FVector(X * 100.0, Z * 100.0, Y * 100.0); }
static constexpr float WALL_H = 2.7f, DOOR_H = 2.1f, T_WALL = 0.12f;

USceneComponent* AHorrorDirector::Group(USceneComponent* Parent, float X, float Y, float Z, float YawJsRad)
{
	USceneComponent* C = NewObject<USceneComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(Parent ? Parent : Root);
	C->SetRelativeLocation(J(X, Y, Z));
	C->SetRelativeRotation(FRotator(0, -FMath::RadiansToDegrees(YawJsRad), 0));
	C->RegisterComponent();
	Keep.Add(C);
	return C;
}

UStaticMeshComponent* AHorrorDirector::Mesh(UStaticMesh* M, UMaterialInterface* Mt, USceneComponent* Parent, FVector LocUE, FRotator Rot, FVector Scale, bool bCollide, bool bShadow)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(M);
	if (Mt) C->SetMaterial(0, Mt);
	C->SetupAttachment(Parent ? Parent : Root);
	C->SetRelativeLocation(LocUE);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(Scale);
	C->SetCastShadow(bShadow);
	if (bCollide)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Block);
	}
	else C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->RegisterComponent();
	Keep.Add(C);
	return C;
}

UStaticMeshComponent* AHorrorDirector::Box(float W, float H, float D, UMaterialInterface* M, float X, float Y, float Z, USceneComponent* Parent, float YawJsRad, bool bCollide, bool bShadow)
{
	return Mesh(Cube, M, Parent, J(X, Y, Z), FRotator(0, -FMath::RadiansToDegrees(YawJsRad), 0), FVector(W, D, H), bCollide, bShadow);
}

UStaticMeshComponent* AHorrorDirector::Cyl(float R, float H, UMaterialInterface* M, float X, float Y, float Z, USceneComponent* Parent, FRotator Rot, bool bCollide)
{
	const FVector S(R * 2.f, R * 2.f, H);
	const FVector O = Cylinder->GetBounds().Origin * S;
	return Mesh(Cylinder, M, Parent, J(X, Y, Z) - Rot.RotateVector(O), Rot, S, bCollide, true);
}

UStaticMeshComponent* AHorrorDirector::Ball(float R, UMaterialInterface* M, float X, float Y, float Z, USceneComponent* Parent, bool bShadow)
{
	const FVector S(R * 2.f);
	const FVector O = SphereMesh->GetBounds().Origin * S;
	return Mesh(SphereMesh, M, Parent, J(X, Y, Z) - O, FRotator::ZeroRotator, S, false, bShadow);
}

// A flat textured card. Wall cards face the parent's +Y (the room side of OnWall); floor cards face up.
UStaticMeshComponent* AHorrorDirector::Card(float W, float H, UMaterialInterface* M, USceneComponent* Parent, float X, float Y, float Z, bool bFloor)
{
	FQuat Q = bFloor ? FQuat(FRotator(0, L(TEXT("FloorCardYaw")), 0)) : FQuat(FRotator(0, 0, 90)) * FQuat(FRotator(L(TEXT("CardPitch")), 0, 0));
	if (!bFloor && L(TEXT("CardFlip")) > 0.5f) Q = FQuat(FVector::YAxisVector, PI) * Q;
	UStaticMeshComponent* C = Mesh(Plane, M, Parent, J(X, Y, Z), Q.Rotator(), FVector(W, H, 1.f), false, false);
	return C;
}

USceneComponent* AHorrorDirector::OnWall(FVector2D A, FVector2D B, float U, float V, float Off)
{
	const FVector2D Dd = (B - A).GetSafeNormal();
	const FVector2D Nn(-Dd.Y, Dd.X);
	const FVector2D Pp = A + Dd * U + Nn * Off;
	return Group(nullptr, Pp.X, V, Pp.Y, FMath::Atan2(-Dd.Y, Dd.X));
}

void AHorrorDirector::AddWall(FVector2D A, FVector2D B, const TArray<FHole>& Holes, const TArray<FLayer>& Lays, const TArray<FTrim>& Trims, float Thick)
{
	USceneComponent* W = OnWall(A, B, 0, 0, 0);
	const float Len = (B - A).Size();
	auto Split = [&](float V0, float V1)
	{
		TArray<FHole> R;
		TArray<float> Cuts = { 0.f, Len };
		for (const FHole& H : Holes) { Cuts.Add(FMath::Clamp(H.U0, 0.f, Len)); Cuts.Add(FMath::Clamp(H.U1, 0.f, Len)); }
		Cuts.Sort();
		for (int32 i = 0; i + 1 < Cuts.Num(); ++i)
		{
			const float a = Cuts[i], b = Cuts[i + 1];
			if (b - a < 1e-3f) continue;
			const FHole* Hit = nullptr;
			for (const FHole& H : Holes) if (H.U0 <= a + 1e-3f && H.U1 >= b - 1e-3f && H.V0 < V1 && H.V1 > V0) { Hit = &H; break; }
			if (!Hit) R.Add({ a, b, V0, V1 });
			else
			{
				if (Hit->V0 > V0) R.Add({ a, b, V0, FMath::Min(V1, Hit->V0) });
				if (Hit->V1 < V1) R.Add({ a, b, FMath::Max(V0, Hit->V1), V1 });
			}
		}
		return R;
	};
	for (const FLayer& Ly : Lays)
		for (const FHole& R : Split(Ly.V0, Ly.V1))
			Box(R.U1 - R.U0, R.V1 - R.V0, Thick, Ly.M, (R.U0 + R.U1) / 2, (R.V0 + R.V1) / 2, -Thick / 2, W);
	for (const FTrim& T : Trims)
		for (const FHole& R : Split(T.V0, T.V1))
			Box(R.U1 - R.U0, R.V1 - R.V0, T.D, T.M, (R.U0 + R.U1) / 2, (R.V0 + R.V1) / 2, T.D / 2, W);
}

void AHorrorDirector::AddFloor(float X0, float X1, float Z0, float Z1, float Y, UMaterialInterface* M, bool bCeil)
{
	const float T = 0.12f;
	Box(X1 - X0, T, Z1 - Z0, M, (X0 + X1) / 2, bCeil ? Y + T / 2 : Y - T / 2, (Z0 + Z1) / 2);
}

USceneComponent* AHorrorDirector::MakeDoor(UMaterialInterface* M, USceneComponent* Parent)
{
	USceneComponent* Gc = Group(Parent, 0, 0, 0, 0);
	const float W = 0.9f, H = 2.04f;
	UStaticMeshComponent* Slab = Box(W, H, 0.045f, M, W / 2, H / 2, 0, Gc);
	Slab->ComponentTags.Add(TEXT("slab"));
	for (int32 s = -1; s <= 1; s += 2)
	{
		Box(W * 0.66f, 0.7f, 0.012f, M, W / 2, 1.5f, s * 0.028f, Gc, 0, false);
		Box(W * 0.66f, 0.75f, 0.012f, M, W / 2, 0.55f, s * 0.028f, Gc, 0, false);
		Ball(0.03f, Mat[TEXT("Brass")], W - 0.09f, 1.0f, s * 0.05f, Gc);
		Cyl(0.035f, 0.01f, Mat[TEXT("Brass")], W - 0.09f, 1.0f, s * 0.027f, Gc, FRotator(0, 0, 90));
	}
	return Gc;
}

void AHorrorDirector::Casing(float CX, float CZ, bool bAlongX)
{
	const float W = 1.0f, T = 0.11f, D = T_WALL + 0.08f;
	UMaterialInterface* M = Mat[TEXT("DarkWood")];
	auto Mk = [&](float SX, float SY, float SZ, float X, float Y, float Z)
	{
		if (bAlongX) Box(SX, SY, SZ, M, X, Y, Z); else Box(SZ, SY, SX, M, Z, Y, X);
	};
	const float A = bAlongX ? CX : CZ, B = bAlongX ? CZ : CX;
	Mk(T, DOOR_H + 0.06f, D, A - W / 2 - T / 2 + 0.02f, (DOOR_H + 0.06f) / 2, B);
	Mk(T, DOOR_H + 0.06f, D, A + W / 2 + T / 2 - 0.02f, (DOOR_H + 0.06f) / 2, B);
	Mk(W + 2 * T, 0.12f, D, A, DOOR_H + 0.04f, B);
}

FPendant AHorrorDirector::Pendant(float X, float Z, bool bWorking)
{
	FPendant Pq;
	Pq.G = Group(nullptr, X, 0, Z, 0);
	Cyl(0.006f, 0.5f, Mat[TEXT("Cord")], 0, WALL_H - 0.25f, 0, Pq.G);
	const FVector S(0.4f, 0.4f, 0.16f);
	const FVector O = Cone->GetBounds().Origin * S;
	Mesh(Cone, Mat[TEXT("Enamel")], Pq.G, J(0, WALL_H - 0.55f, 0) - O, FRotator::ZeroRotator, S, false, true);
	Cyl(0.03f, 0.05f, Mat[TEXT("Brass")], 0, WALL_H - 0.49f, 0, Pq.G);
	Pq.BulbMID = bWorking ? Simple(FLinearColor(1.f, 0.95f, 0.82f), 0.2f, 0, FLinearColor(1.f, 0.78f, 0.5f), 0) : nullptr;
	Pq.Bulb = Ball(0.045f, bWorking ? (UMaterialInterface*)Pq.BulbMID : Mat[TEXT("GlassDead")], 0, WALL_H - 0.66f, 0, Pq.G, false);
	return Pq;
}

USceneComponent* AHorrorDirector::PicFrame(UMaterialInterface* M, float W, float H, float X, float Y, float Z, float RotYJs)
{
	USceneComponent* Gc = Group(nullptr, X, Y, Z, RotYJs);
	UStaticMeshComponent* Fr = Box(W + 0.08f, H + 0.08f, 0.03f, Mat[TEXT("DarkWood")], 0, 0, 0, Gc);
	Fr->ComponentTags.Add(TEXT("frame"));
	Box(W + 0.02f, H + 0.02f, 0.032f, Mat[TEXT("Mat")], 0, 0, 0, Gc, 0, false);
	Card(W, H, M, Gc, 0, 0, 0.0175f);
	return Gc;
}

void AHorrorDirector::Crate(float W, float H, float D, float X, float Y, float Z, float YawJs)
{
	USceneComponent* Gc = Group(nullptr, X, Y, Z, YawJs);
	UMaterialInterface* Body = Mat[TEXT("DoorWood")];
	UMaterialInterface* Edge = Mat[TEXT("DarkWood")];
	Box(W * 0.97f, H * 0.97f, D * 0.97f, Body, 0, 0, 0, Gc);
	const float e = 0.045f;
	for (int32 sx = -1; sx <= 1; sx += 2)
		for (int32 sz = -1; sz <= 1; sz += 2)
		{
			Box(e, H, e, Edge, sx * (W / 2 - e / 2), 0, sz * (D / 2 - e / 2), Gc, 0, false);
			Box(W, e, e, Edge, 0, sx * (H / 2 - e / 2), sz * (D / 2 - e / 2), Gc, 0, false);
			Box(e, e, D, Edge, sz * (W / 2 - e / 2), sx * (H / 2 - e / 2), 0, Gc, 0, false);
		}
	Box(W * 0.985f, e * 0.8f, e * 0.5f, Edge, 0, 0, D / 2, Gc, 0, false);
	Box(W * 0.985f, e * 0.8f, e * 0.5f, Edge, 0, 0, -D / 2, Gc, 0, false);
}

FBox AHorrorDirector::HBox(float W, float H, float D, float X, float Y, float Z) const
{
	return FBox(J(X - W / 2, Y - H / 2, Z - D / 2), J(X + W / 2, Y + H / 2, Z + D / 2));
}

UStaticMeshComponent* AHorrorDirector::PlaceModel(UStaticMesh* M, float Yaw, float Size, int32 Axis, FVector2D PosJs, float FloorY, FVector& OutSizeM)
{
	const FBox Bb = M->GetBoundingBox();
	const FVector Ext = Bb.GetSize();
	const bool bSwap = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Yaw))) > 0.5f;
	const FVector SizeW(bSwap ? Ext.Y : Ext.X, bSwap ? Ext.X : Ext.Y, Ext.Z);   // UE axes after rotation
	const float S = (Axis == 1 ? Size * 100.f / SizeW.Z : Size * 100.f / SizeW.X);
	OutSizeM = FVector(SizeW.X * S / 100.f, SizeW.Z * S / 100.f, SizeW.Y * S / 100.f);   // js: x size, height, z size
	const FRotator R(0, Yaw, 0);
	const FVector Pivot(Bb.GetCenter().X, Bb.GetCenter().Y, Bb.Min.Z);
	UStaticMeshComponent* C = Mesh(M, nullptr, Root, J(PosJs.X, FloorY, PosJs.Y) - R.RotateVector(Pivot * S), R, FVector(S), true, true);
	return C;
}

float AHorrorDirector::SurfaceY(float X, float Z, float YFrom, float YTo, float Def) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HorrorSurface), true);
	if (GetWorld()->LineTraceSingleByChannel(Hit, J(X, YFrom, Z), J(X, YTo, Z), ECC_Visibility, Q))
		return Hit.ImpactPoint.Z / 100.f;
	return Def;
}

void AHorrorDirector::AddGlint(USceneComponent* Host, float Up, TFunction<bool()> Vis)
{
	FGlint Gl;
	Gl.MID = UMaterialInstanceDynamic::Create(MGlint, this); Keep.Add(Gl.MID);
	Gl.Comp = Mesh(Plane, Gl.MID, Host, FVector(0, 0, Up * 100.f), FRotator::ZeroRotator, FVector(0.09f), false, false);
	Gl.Comp->SetAbsolute(false, true, true);
	Gl.Phase = FMath::FRand() * 6.28f;
	Gl.Visible = MoveTemp(Vis);
	Glints.Add(Gl);
}

void AHorrorDirector::BuildWorld()
{
	UMaterialInterface* DarkWood = Mat[TEXT("DarkWood")];
	// ---- hallway  x[-2,14] z[-1,1]
	const TArray<FLayer> HallL = { {0, 1.0f, Mat[TEXT("Wainscot")]}, {1.0f, WALL_H, Mat[TEXT("Wallpaper")]} };
	const TArray<FTrim> HallT = { {0, 0.12f, 0.025f, DarkWood}, {0.98f, 1.04f, 0.035f, DarkWood}, {WALL_H - 0.09f, WALL_H, 0.05f, Mat[TEXT("Ceiling")]} };
	const TArray<FLayer> StudyL = { {0, 0.95f, DarkWood}, {0.95f, WALL_H, Mat[TEXT("StudyPaper")]} };
	const TArray<FTrim> StudyT = { {0, 0.1f, 0.03f, DarkWood}, {0.93f, 0.99f, 0.04f, DarkWood}, {WALL_H - 0.1f, WALL_H, 0.06f, DarkWood} };
	const TArray<FLayer> StoreL = { {0, WALL_H, Mat[TEXT("Plaster")]} };
	const TArray<FTrim> StoreT = { {0, 0.1f, 0.02f, Mat[TEXT("Iron")]} };
	const float Outer = 0.25f, Shared = 0.055f;
	using V2 = FVector2D;
	AddWall(V2(-2, -1), V2(14, -1), {}, HallL, HallT, Outer);                                  // N
	AddWall(V2(14, 1), V2(-2, 1), { {13.5f, 14.5f, 0, DOOR_H} }, HallL, HallT, Shared);        // S (storage door)
	AddWall(V2(-2, 1), V2(-2, -1), {}, HallL, HallT, Outer);                                   // W (front door)
	AddWall(V2(14, -1), V2(14, 1), { {0.5f, 1.5f, 0, DOOR_H} }, HallL, HallT, Shared);         // E (study door)
	AddFloor(-2.3f, 14.06f, -1.3f, 1.06f, 0, Mat[TEXT("Terrazzo")], false);
	AddFloor(-2.3f, 14.06f, -1.3f, 1.06f, WALL_H, Mat[TEXT("Ceiling")], true);
	// ---- storage x[-2,2] z[1.12,5]
	const float SZ0 = 1 + T_WALL;
	AddWall(V2(-2, SZ0), V2(2, SZ0), { {1.5f, 2.5f, 0, DOOR_H} }, StoreL, StoreT, Shared);
	AddWall(V2(2, SZ0), V2(2, 5), {}, StoreL, StoreT, Outer);
	AddWall(V2(2, 5), V2(-2, 5), {}, StoreL, StoreT, Outer);
	AddWall(V2(-2, 5), V2(-2, SZ0), {}, StoreL, StoreT, Outer);
	AddFloor(-2.3f, 2.3f, 1.06f, 5.3f, 0, Mat[TEXT("Concrete")], false);
	AddFloor(-2.3f, 2.3f, 1.06f, 5.3f, WALL_H, Mat[TEXT("Plaster")], true);
	// ---- study x[14.12,19] z[-2.5,2.5]
	const float X0 = 14 + T_WALL;
	AddWall(V2(X0, 2.5f), V2(X0, -2.5f), { {2.0f, 3.0f, 0, DOOR_H} }, StudyL, StudyT, Shared);
	AddWall(V2(X0, -2.5f), V2(19, -2.5f), {}, StudyL, StudyT, Outer);
	AddWall(V2(19, -2.5f), V2(19, 2.5f), {}, StudyL, StudyT, Outer);
	AddWall(V2(19, 2.5f), V2(X0, 2.5f), {}, StudyL, StudyT, Outer);
	AddFloor(14.06f, 19.3f, -2.8f, 2.8f, 0, Mat[TEXT("WoodFloor")], false);
	AddFloor(14.06f, 19.3f, -2.8f, 2.8f, WALL_H, Mat[TEXT("Ceiling")], true);

	// ---- door casings and thresholds
	Casing(0, 1 + T_WALL / 2, true);
	Casing(14 + T_WALL / 2, 0, false);
	Box(1.0f, 0.02f, T_WALL, DarkWood, 0, 0.01f, 1 + T_WALL / 2, nullptr, 0, true, false);
	Box(T_WALL, 0.02f, 1.0f, DarkWood, 14 + T_WALL / 2, 0.01f, 0, nullptr, 0, true, false);

	// ---- doors
	{ USceneComponent* D = MakeDoor(Mat[TEXT("DoorWood")], nullptr); D->SetRelativeLocation(J(-0.5f, 0, 1 + T_WALL)); D->SetRelativeRotation(FRotator(0, 100, 0)); }
	{ USceneComponent* D = MakeDoor(Mat[TEXT("DoorWood")], nullptr); D->SetRelativeLocation(J(X0, 0, -0.5f)); D->SetRelativeRotation(FRotator(0, -8, 0)); }
	MakeDoor(DarkWood, OnWall(V2(-2, -1), V2(14, -1), 6.0f, 0, 0.03f));
	MakeDoor(DarkWood, OnWall(V2(14, 1), V2(-2, 1), 4.1f, 0, 0.03f));
	auto DoorFrame = [&](V2 A, V2 B, float U)
	{
		USceneComponent* Gc = OnWall(A, B, U, 0, 0.03f);
		Box(0.08f, DOOR_H + 0.08f, 0.06f, DarkWood, -0.49f, (DOOR_H + 0.08f) / 2, 0, Gc);
		Box(0.08f, DOOR_H + 0.08f, 0.06f, DarkWood, 0.49f, (DOOR_H + 0.08f) / 2, 0, Gc);
		Box(1.06f, 0.1f, 0.06f, DarkWood, 0, DOOR_H + 0.05f, 0, Gc);
	};
	DoorFrame(V2(-2, -1), V2(14, -1), 6.45f);
	DoorFrame(V2(14, 1), V2(-2, 1), 4.55f);
	// front door, chained
	{
		USceneComponent* D = MakeDoor(DarkWood, OnWall(V2(-2, 1), V2(-2, -1), 0.55f, 0, 0.03f));
		TArray<USceneComponent*> Kids; D->GetChildrenComponents(false, Kids);
		for (USceneComponent* K : Kids) if (K->ComponentHasTag(TEXT("slab"))) ExitSlab = Cast<UStaticMeshComponent>(K);
		USceneComponent* Ch = OnWall(V2(-2, 1), V2(-2, -1), 1.0f, 0, 0.0f);
		FVector Prev = FVector::ZeroVector;
		for (int32 i = 0; i < 16; ++i)
		{
			const float t = i / 15.f;
			const FVector Pq(-0.36f + 0.72f * t, 1.25f - 0.32f * FMath::Sin(t * PI) * 0.6f - 0.15f * t, 0.065f);
			UStaticMeshComponent* Lk = Mesh(Cube, Mat[TEXT("Iron")], Ch, J(Pq.X, Pq.Y, Pq.Z), FRotator(0, 0, (i % 2) ? 90.f : 0.f), FVector(0.06f, 0.014f, 0.032f), false, true);
			if (i > 0) Lk->SetRelativeRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(Pq.Y - Prev.Y, Pq.X - Prev.X)), 0, (i % 2) ? 90.f : 0.f));
			Prev = Pq;
		}
		Box(0.07f, 0.09f, 0.03f, Mat[TEXT("Brass")], 0.05f, 1.0f, 0.085f, Ch, 0, false);
		Cyl(0.006f, 0.06f, Mat[TEXT("Iron")], 0.03f, 1.07f, 0.085f, Ch);
		Cyl(0.006f, 0.06f, Mat[TEXT("Iron")], 0.07f, 1.07f, 0.085f, Ch);
	}

	// ---- pendants
	Pendant(3, 0, false); Pendant(9.5f, 0, false); Pendant(0, 3, false);
	StudyLamp = Pendant(16.5f, 0, true);

	// ---- hallway cabinet, vase, photos, radiator
	Box(1.3f, 0.78f, 0.42f, DarkWood, 2.9f, 0.39f, -1 + 0.21f);
	Box(1.36f, 0.03f, 0.46f, DarkWood, 2.9f, 0.795f, -1 + 0.23f);
	for (int32 i = 0; i < 2; ++i) Box(0.6f, 0.6f, 0.01f, Mat[TEXT("DoorWood")], 2.9f + (i ? 0.32f : -0.32f), 0.4f, -1 + 0.425f, nullptr, 0, false);
	Box(0.9f, 0.004f, 0.38f, Mat[TEXT("Lace")], 2.9f, 0.812f, -1 + 0.23f, nullptr, 0, false);
	Cyl(0.055f, 0.26f, Mat[TEXT("Ceramic")], 2.6f, 0.812f + 0.13f, -0.8f);
	Ball(0.075f, Mat[TEXT("Ceramic")], 2.6f, 0.9f, -0.8f);
	for (int32 i = 0; i < 4; ++i) Cyl(0.003f, 0.42f, Mat[TEXT("Cord")], 2.6f + (i - 1.5f) * 0.02f, 1.2f, -0.8f + (i % 2) * 0.02f, nullptr, FRotator(0, 0, (i - 1.5f) * 8.f));
	PicFrame(Mat[TEXT("Photo")], 0.34f, 0.42f, 2.9f, 1.65f, -1 + 0.02f, 0);
	PicFrame(Mat[TEXT("Photo2")], 0.26f, 0.32f, 8.2f, 1.6f, -1 + 0.02f, 0);
	PicFrame(Mat[TEXT("Photo3")], 0.42f, 0.3f, 11.4f, 1.7f, 1 - 0.02f, PI);
	// radiator under the window-less end wall
	{
		USceneComponent* Rd = Group(nullptr, 7.6f, 0, -1 + 0.09f, 0);
		for (int32 i = 0; i < 12; ++i) Box(0.05f, 0.62f, 0.09f, Mat[TEXT("Iron")], -0.33f + i * 0.06f, 0.42f, 0, Rd, 0, false);
		Box(0.76f, 0.04f, 0.06f, Mat[TEXT("Iron")], 0, 0.14f, 0, Rd, 0, false);
		Cyl(0.015f, 0.14f, Mat[TEXT("Iron")], 0.36f, 0.07f, 0, Rd);
	}
	// ---- storage: crates, cabinet, switch, pipes
	Crate(0.6f, 0.5f, 0.5f, 1.55f, 0.25f, 3.1f, 0);
	Crate(0.5f, 0.4f, 0.42f, 1.6f, 0.7f, 3.05f, 0.12f);
	Crate(0.45f, 0.45f, 0.45f, 1.5f, 0.225f, 4.4f, -0.2f);
	Box(0.46f, 0.92f, 0.85f, DarkWood, -1.74f, 0.46f, 3.1f);
	Box(0.5f, 0.03f, 0.89f, DarkWood, -1.74f, 0.935f, 3.1f);
	Box(0.01f, 0.8f, 0.38f, Mat[TEXT("DoorWood")], -1.505f, 0.46f, 2.9f, nullptr, 0, false);
	Box(0.01f, 0.8f, 0.38f, Mat[TEXT("DoorWood")], -1.505f, 0.46f, 3.3f, nullptr, 0, false);
	Box(0.08f, 0.12f, 0.015f, Mat[TEXT("Cream")], 0.8f, 1.3f, SZ0 + 0.008f);
	Box(0.02f, 0.035f, 0.02f, Mat[TEXT("Switch")], 0.8f, 1.3f, SZ0 + 0.02f, nullptr, 0, false);
	Cyl(0.04f, 4.0f, Mat[TEXT("Iron")], -1.2f, WALL_H - 0.12f, 3.0f, nullptr, FRotator(0, 0, 90));
	Cyl(0.025f, 4.0f, Mat[TEXT("Iron")], -1.0f, WALL_H - 0.1f, 3.0f, nullptr, FRotator(0, 0, 90));
	// ---- study: rug, chair, portrait
	Card(2.6f, 1.9f, Mat[TEXT("Rug")], nullptr, 16.6f, 0.006f, 0.1f, true);
	{
		USceneComponent* Ch = Group(nullptr, 16.15f, 0, -1.25f, 0.35f);
		Box(0.46f, 0.04f, 0.44f, DarkWood, 0, 0.46f, 0, Ch);
		for (int32 sx = -1; sx <= 1; sx += 2) for (int32 sz = -1; sz <= 1; sz += 2) Box(0.04f, 0.46f, 0.04f, DarkWood, sx * 0.2f, 0.23f, sz * 0.19f, Ch, 0, false);
		Box(0.04f, 0.5f, 0.04f, DarkWood, -0.2f, 0.73f, 0.2f, Ch, 0, false);
		Box(0.04f, 0.5f, 0.04f, DarkWood, 0.2f, 0.73f, 0.2f, Ch, 0, false);
		Box(0.44f, 0.12f, 0.03f, DarkWood, 0, 0.92f, 0.2f, Ch, 0, false);
	}
	USceneComponent* Pt = PicFrame(Mat[TEXT("Portrait")], 0.42f, 0.62f, X0 + 0.02f, 1.55f, -1.45f, PI / 2);
	TArray<USceneComponent*> Kids; Pt->GetChildrenComponents(false, Kids);
	for (USceneComponent* K : Kids) if (K->ComponentHasTag(TEXT("frame"))) PortraitComp = Cast<UStaticMeshComponent>(K);

	// ---- glow-in-the-dark numbers (visible only after the eyes adapt)
	const TCHAR* MarkTex[3] = { TEXT("/Game/Tex/T_mark1.T_mark1"), TEXT("/Game/Tex/T_mark2.T_mark2"), TEXT("/Game/Tex/T_mark3.T_mark3") };
	const FVector MarkPos[3] = { FVector(2.25f, 1.45f, 0), FVector(14 - 7.7f, 1.35f, 1), FVector(14 - 10.3f, 1.35f, 1) };
	for (int32 i = 0; i < 3; ++i)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(MGlow, this); Keep.Add(M);
		M->SetTextureParameterValue(TEXT("Tex"), Load<UTexture>(MarkTex[i]));
		M->SetScalarParameterValue(TEXT("Intensity"), 0);
		USceneComponent* W = MarkPos[i].Z < 0.5f ? OnWall(V2(-2, -1), V2(14, -1), MarkPos[i].X, MarkPos[i].Y, 0.012f) : OnWall(V2(14, 1), V2(-2, 1), MarkPos[i].X, MarkPos[i].Y, 0.012f);
		Card(0.62f, 0.62f, M, W, 0, 0, 0);
		Marks.Add(M);
	}
}

void AHorrorDirector::BuildItems()
{
	const float X0 = 14 + T_WALL;
	UMaterialInterface* Brass = Mat[TEXT("Brass")];
	auto MakeBattery = [&](FVector Pq)
	{
		USceneComponent* Gc = Group(nullptr, Pq.X, Pq.Y, Pq.Z, 0.4f);
		Cyl(0.017f, 0.058f, Mat[TEXT("BatBody")], 0, 0.029f, 0, Gc);
		Cyl(0.0173f, 0.026f, Mat[TEXT("BatLabel")], 0, 0.035f, 0, Gc);
		Cyl(0.006f, 0.006f, Brass, 0, 0.061f, 0, Gc);
		return Gc;
	};
	auto MakeNote = [&](FVector Pq, float Yaw)
	{
		USceneComponent* Gc = Group(nullptr, Pq.X, Pq.Y, Pq.Z, Yaw);
		Box(0.2f, 0.003f, 0.27f, Mat[TEXT("Paper")], 0, 0.0015f, 0, Gc, 0, false, true);
		Box(0.12f, 0.0005f, 0.004f, Mat[TEXT("Ink")], -0.01f, 0.0032f, -0.06f, Gc, 0, false, false);
		Box(0.15f, 0.0005f, 0.004f, Mat[TEXT("Ink")], 0.0f, 0.0032f, -0.03f, Gc, 0, false, false);
		Box(0.1f, 0.0005f, 0.004f, Mat[TEXT("Ink")], -0.02f, 0.0032f, 0.0f, Gc, 0, false, false);
		return Gc;
	};
	auto MakeFuse = [&](FVector Pq, float Yaw, USceneComponent* Parent)
	{
		USceneComponent* Gc = Group(Parent, Pq.X, Pq.Y, Pq.Z, Yaw);
		Cyl(0.011f, 0.045f, Mat[TEXT("FuseGlass")], 0, 0.011f, 0, Gc, FRotator(90, 0, 0));
		Cyl(0.012f, 0.01f, Brass, -0.025f, 0.011f, 0, Gc, FRotator(90, 0, 0));
		Cyl(0.012f, 0.01f, Brass, 0.025f, 0.011f, 0, Gc, FRotator(90, 0, 0));
		return Gc;
	};

	// ---- desk (study north wall)
	FVector Ds;
	UStaticMeshComponent* Desk = PlaceModel(Load<UStaticMesh>(TEXT("/Game/Models/Desk/desk.desk")), L(TEXT("DeskYaw")), 1.45f, 0, FVector2D(16.5f, 0), 0, Ds);
	const float DeskZ = -2.5f + Ds.Z / 2 + 0.04f;
	Desk->SetWorldLocation(Desk->GetComponentLocation() + FVector(0, DeskZ * 100.f, 0));
	const float DeskTop = SurfaceY(16.5f, DeskZ, 1.4f, 0.3f, Ds.Y);
	const float DrawerY = DeskTop - 0.1f, FrontZ = DeskZ + Ds.Z / 2;
	Item.Drawer = Group(nullptr, 16.5f, DrawerY, FrontZ + 0.004f, 0);
	Box(0.11f, 0.04f, 0.012f, Brass, 0, 0, 0, Item.Drawer, 0, false);
	for (int32 i = 0; i < 3; ++i) Cyl(0.008f, 0.012f, Mat[TEXT("DarkBrass")], -0.025f + i * 0.025f, 0, 0.008f, Item.Drawer, FRotator(90, 0, 0));
	Item.DrawerBase = Item.Drawer->GetRelativeLocation();
	AddGlint(Item.Drawer, 0.02f, [this] { return !G.DrawerOpen; });
	const FBox DeskBox = Desk->Bounds.GetBox();
	{ FHot H; H.Id = TEXT("drawer"); H.Label = TEXT("上鎖的抽屜"); H.From = { TEXT("T") }; H.Boxes = { HBox(0.5f, 0.2f, 0.15f, 16.5f, DrawerY, FrontZ), DeskBox };
	  H.Act = [this] { if (G.DrawerOpen) SetMsg(TEXT("抽屜已經空了。")); else OpenLock(); }; AddHot(MoveTemp(H)); }
	Item.Note2 = MakeNote(FVector(16.5f - 0.42f, DeskTop + 0.003f, DeskZ + 0.05f), 0.25f);
	AddGlint(Item.Note2, 0.03f, [this] { return !G.Note2; });
	{ FHot H; H.Id = TEXT("note2"); H.Label = TEXT("紙條"); H.From = { TEXT("T") }; H.Boxes = { HBox(0.3f, 0.12f, 0.3f, 16.5f - 0.42f, DeskTop + 0.04f, DeskZ + 0.05f) };
	  H.Show = [this] { return !G.Note2; };
	  H.Act = [this] { G.Note2 = true; G.InvNote2 = true; Sfx(TEXT("pickup"), 0.8f); ApplyWorldState(false); PickNote(2); }; AddHot(MoveTemp(H)); }

	// ---- fuse box (study east wall)
	FVector Fs;
	UStaticMeshComponent* Fb = PlaceModel(Load<UStaticMesh>(TEXT("/Game/Models/Fusebox/fusebox.fusebox")), L(TEXT("FuseYaw")), 0.62f, 0, FVector2D(0, 0), 1.15f, Fs);
	Fb->SetWorldLocation(Fb->GetComponentLocation() + FVector((19 - Fs.X / 2 - 0.01f) * 100.f, 0, 0));
	{ FHot H; H.Id = TEXT("fusebox"); H.Label = TEXT("保險絲盒"); H.From = { TEXT("T") }; H.Boxes = { Fb->Bounds.GetBox().ExpandBy(3.f) };
	  H.Act = [this] { InstallFuse(); }; AddHot(MoveTemp(H)); }
	Item.FuseInBox = MakeFuse(FVector(19 - Fs.X - 0.005f, 1.15f + Fs.Y * 0.42f, 0.06f), 0, nullptr);
	Item.FuseInBox->SetRelativeRotation(FRotator(0, 0, 90));
	Ball(0.008f, Mat[TEXT("Led")], 19 - Fs.X - 0.005f, 1.15f + Fs.Y + 0.03f, 0.2f, nullptr, false);

	// ---- shelves (storage south wall, study south wall)
	UStaticMesh* ShelfMesh = Load<UStaticMesh>(TEXT("/Game/Models/Shelf/shelf.shelf"));
	FVector Ss;
	UStaticMeshComponent* Sh1 = PlaceModel(ShelfMesh, L(TEXT("ShelfYaw")), 1.85f, 1, FVector2D(0.1f, 0), 0, Ss);
	Sh1->SetWorldLocation(Sh1->GetComponentLocation() + FVector(0, (5 - Ss.Z / 2 - 0.03f) * 100.f, 0));
	UStaticMeshComponent* Sh2 = PlaceModel(ShelfMesh, L(TEXT("ShelfYaw")), 1.85f, 1, FVector2D(16.9f, 0), 0, Ss);
	Sh2->SetWorldLocation(Sh2->GetComponentLocation() + FVector(0, (2.5f - Ss.Z / 2 - 0.03f) * 100.f, 0));
	auto OnShelf = [&](float Sx, float Sz, float Dx)
	{
		const float x = Sx + Dx, z = Sz - Ss.Z * 0.22f;
		return FVector(x, SurfaceY(x, z, 1.35f, 0.95f, 0.95f), z);
	};
	const FVector PA = OnShelf(0.1f, 5 - Ss.Z / 2 - 0.03f, 0.32f);
	Item.BatA = MakeBattery(PA);
	AddGlint(Item.BatA, 0.075f, [this] { return P[TEXT("spares")] >= 1 && !G.BatA; });
	{ FHot H; H.Id = TEXT("batA"); H.Label = TEXT("電池"); H.From = { TEXT("S") }; H.Boxes = { HBox(0.22f, 0.18f, 0.22f, PA.X, PA.Y + 0.05f, PA.Z) };
	  H.Show = [this] { return P[TEXT("spares")] >= 1 && !G.BatA; };
	  H.Act = [this] { G.BatA = true; G.Spares++; Sfx(TEXT("pickup"), 0.8f); SetMsg(TEXT("拿到一顆備用電池。（R 換電池）")); ApplyWorldState(false); }; AddHot(MoveTemp(H)); }
	const FVector PB = OnShelf(16.9f, 2.5f - Ss.Z / 2 - 0.03f, -0.25f);
	Item.BatB = MakeBattery(PB);
	AddGlint(Item.BatB, 0.075f, [this] { return P[TEXT("spares")] >= 2 && !G.BatB; });
	{ FHot H; H.Id = TEXT("batB"); H.Label = TEXT("電池"); H.From = { TEXT("T") }; H.Boxes = { HBox(0.22f, 0.18f, 0.22f, PB.X, PB.Y + 0.05f, PB.Z) };
	  H.Show = [this] { return P[TEXT("spares")] >= 2 && !G.BatB; };
	  H.Act = [this] { G.BatB = true; G.Spares++; Sfx(TEXT("pickup"), 0.8f); SetMsg(TEXT("拿到一顆備用電池。")); ApplyWorldState(false); }; AddHot(MoveTemp(H)); }

	// ---- note 1 on the crate, fuse on the cabinet, light switch
	const float CrateTop = SurfaceY(1.58f, 3.05f, 1.3f, 0.3f, 0.905f);
	Item.Note1 = MakeNote(FVector(1.58f, CrateTop + 0.002f, 3.05f), -0.4f);
	AddGlint(Item.Note1, 0.03f, [this] { return !G.Note1; });
	{ FHot H; H.Id = TEXT("note1"); H.Label = TEXT("紙條"); H.From = { TEXT("S") }; H.Boxes = { HBox(0.32f, 0.12f, 0.32f, 1.58f, CrateTop + 0.03f, 3.05f) };
	  H.Show = [this] { return !G.Note1; };
	  H.Act = [this] { G.Note1 = true; G.InvNote1 = true; Sfx(TEXT("pickup"), 0.8f); ApplyWorldState(false); PickNote(1); }; AddHot(MoveTemp(H)); }
	Item.Fuse = MakeFuse(FVector(-1.72f, 0.95f, 3.15f), 0.6f, nullptr);
	AddGlint(Item.Fuse, 0.04f, [this] { return !G.Fuse; });
	{ FHot H; H.Id = TEXT("fuse"); H.Label = TEXT("保險絲"); H.From = { TEXT("S") }; H.Boxes = { HBox(0.25f, 0.14f, 0.25f, -1.72f, 0.99f, 3.15f) };
	  H.Show = [this] { return !G.Fuse; };
	  H.Act = [this] { G.Fuse = true; G.InvFuse = true; Sfx(TEXT("pickup"), 0.8f); SetMsg(TEXT("撿到一個保險絲。")); ApplyWorldState(false); }; AddHot(MoveTemp(H)); }
	{ FHot H; H.Id = TEXT("switch"); H.Label = TEXT("電燈開關"); H.From = { TEXT("S") }; H.Boxes = { HBox(0.2f, 0.25f, 0.1f, 0.8f, 1.3f, 1 + T_WALL + 0.03f) };
	  H.Act = [this] { Sfx(TEXT("flash_click"), 0.5f, 0.8f); SetMsg(TEXT("按了好幾下……這裡的燈不會亮。")); }; AddHot(MoveTemp(H)); }
	// ---- doors you can walk through even in the dark
	{ FHot H; H.Id = TEXT("storeDoor"); H.Label = TEXT("門"); H.Nav = { {TEXT("S"), TEXT("S.N")}, {TEXT("A"), TEXT("A.S")} }; H.Boxes = { HBox(0.95f, DOOR_H, 0.06f, 0, DOOR_H / 2, 1 + T_WALL / 2) }; AddHot(MoveTemp(H)); }
	{ FHot H; H.Id = TEXT("studyDoor"); H.Label = TEXT("門"); H.Nav = { {TEXT("C"), TEXT("C.E")}, {TEXT("T"), TEXT("T.W")} }; H.Boxes = { HBox(0.06f, DOOR_H, 0.95f, 14 + T_WALL / 2, DOOR_H / 2, 0) }; AddHot(MoveTemp(H)); }
	// ---- front door
	{ FHot H; H.Id = TEXT("exit"); H.Label = TEXT("大門"); H.From = { TEXT("A") }; H.MaxDist = 320.f; H.Boxes = { ExitSlab ? ExitSlab->Bounds.GetBox().ExpandBy(2.f) : HBox(0.1f, 2.0f, 0.9f, -1.95f, 1.0f, 0) };
	  H.Act = [this] { if (G.InvKey) Escape(); else { Sfx(TEXT("flash_click"), 0.3f, 0.6f); SetMsg(TEXT("大門被鐵鍊鎖住了。需要鑰匙。")); } }; AddHot(MoveTemp(H)); }
	// ---- portrait
	{ FHot H; H.Id = TEXT("portrait"); H.Label = TEXT("照片"); H.From = { TEXT("T") }; H.Boxes = { PortraitComp ? PortraitComp->Bounds.GetBox().ExpandBy(2.f) : HBox(0.1f, 0.7f, 0.5f, X0 + 0.02f, 1.55f, -1.45f) };
	  H.Act = [this] { SetMsg(IsLit(TEXT("T")) ? TEXT("一張發黃的照片。照片裡的女孩……好像在看著你。") : TEXT("一張照片。太暗了，看不清楚。")); }; AddHot(MoveTemp(H)); }
}
