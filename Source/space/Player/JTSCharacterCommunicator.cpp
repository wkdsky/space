#include "space/Player/JTSCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CoreGlobals.h"
#include "Curves/CurveFloat.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Math/RotationMatrix.h"
#include "SceneView.h"
#include "UObject/Package.h"
#include "space/Components/JTSHandScannerComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSStellarWeaponComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Core/JTSGameState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/UI/JTSCommunicatorScreen.h"

bool AJTSCharacter::HasCommunicatorInHand() const
{
    return InventoryComponent && InventoryComponent->GetActiveItemId() == EJTSItemId::PortableCommunicator
        && HealthComponent && !HealthComponent->IsDead() && !IsBoarded() && !IsWindCarried()
        && !GetActiveWindrowTurner() && !(WallClimbComponent && WallClimbComponent->IsClimbing())
        && !(StellarWeaponComponent && StellarWeaponComponent->HasActiveWeapon());
}

bool AJTSCharacter::IsCommunicatorFocused() const
{
    return IsLocallyControlled() ? bLocalCommunicatorFocus : bCommunicatorFocus;
}

bool AJTSCharacter::IsCommunicatorFocusedInFirstPerson() const
{
    return IsCommunicatorFocused() && (IsLocallyControlled() ? bFirstPersonView : bCommunicatorFocusFirstPerson);
}

void AJTSCharacter::ServerActivateBMUV_Implementation(int32 Zone)
{
    if (Zone < 0 || Zone >= 8 || !bCommunicatorFocus || !bCommunicatorFocusFirstPerson || !CanFocusCommunicator()) return;
    for (TActorIterator<AJTSGreenhouseLightZone> It(GetWorld()); It; ++It)
        if (It->bUVPanel && It->ZoneIndex == Zone && It->ActivateUV(*this)) return;
}

void AJTSCharacter::RequestB3Condenser(AJTSIcePoolGrid* Pool, int32 Zone)
{
    if (IsValid(Pool) && IsLocallyControlled() && IsCommunicatorFocusedInFirstPerson())
        ServerActivateB3Condenser(nullptr, Zone);
}

void AJTSCharacter::ServerActivateB3Condenser_Implementation(AJTSIcePoolGrid* Pool, int32 Zone)
{
    if (!bCommunicatorFocus || !bCommunicatorFocusFirstPerson || !CanFocusCommunicator()) return;
    if (IsValid(Pool))
    {
        if (Pool->GetWorld() == GetWorld()) Pool->ActivateCondenser(Zone, *this);
        return;
    }
    // The zone number is an intent. Resolve its pool from the server's current player position.
    for (TActorIterator<AJTSIcePoolGrid> It(GetWorld()); It; ++It)
        if (It->ContainsTacticalLocation(GetActorLocation()))
        {
            It->ActivateCondenser(Zone, *this);
            return;
        }
}

EJTSCommunicatorState AJTSCharacter::GetCommunicatorState() const
{
    if (!HasCommunicatorInHand()) return EJTSCommunicatorState::Holstered;
    return IsCommunicatorFocused() ? EJTSCommunicatorState::FocusedInteractive : EJTSCommunicatorState::AngledHandheld;
}

bool AJTSCharacter::CanFocusCommunicator() const
{
    const auto* Movement = GetCharacterMovement();
    return HasCommunicatorInHand() && CanUseNormalGameplayInput(false) && Movement
        && Movement->MovementMode != MOVE_None;
}

UInputAction* AJTSCharacter::FindTerminalAction(FName Id) const
{
    if (Id == "Interact") return InteractAction;
    if (Id == "Equip") return EquipAction;
    if (Id == "Reload") return ReloadAction;
    return nullptr;
}

FKey AJTSCharacter::GetTerminalActionKey(FName Id) const
{
    const auto* Local = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
    if (Local && Local->Profile)
    {
        if (const auto* Key = Local->Profile->ActionKeys.Find(Id)) return *Key;
    }
    if (Id == "Interact") return EKeys::E;
    if (Id == "Equip") return EKeys::F;
    return EKeys::T;
}

void AJTSCharacter::RestoreTerminalKeys()
{
    const auto* Local = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
    if (!Local || !Local->Profile || !InputMappingContext) return;
    for (FName Id : {FName("Interact"), FName("Equip"), FName("Reload")})
    {
        auto* Action = FindTerminalAction(Id);
        const FKey* Key = Local->Profile->ActionKeys.Find(Id);
        if (!Action || !Key) continue;
        InputMappingContext->UnmapAllKeysFromAction(Action);
        InputMappingContext->MapKey(Action, *Key);
    }
}

bool AJTSCharacter::CaptureTerminalKey(FKey Key)
{
    if (PendingKeyAction.IsNone() || !InputMappingContext) return false;
    if (Key == EKeys::Escape)
    {
        PendingKeyAction = NAME_None;
        return true;
    }
    if (Key.IsMouseButton() || Key == EKeys::MouseX || Key == EKeys::MouseY) return false;

    const FString KeyName = Key.GetFName().ToString();
    if (KeyName.Len() != 1 || !FChar::IsAlpha(KeyName[0]) || Key == EKeys::I || Key == EKeys::M) return true;
    const auto* Action = FindTerminalAction(PendingKeyAction);
    for (const auto& Mapping : InputMappingContext->GetMappings())
    {
        if (Mapping.Key == Key && Mapping.Action != Action) return true;
    }
    auto* Local = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
    if (!Local || !Local->Profile || !Action) return true;
    Local->Profile->ActionKeys.Add(PendingKeyAction, Key);
    PendingKeyAction = NAME_None;
    RestoreTerminalKeys();
    Local->Save();
    if (RegisteredInputSubsystem.IsValid()) RegisteredInputSubsystem->RequestRebuildControlMappings();
    return true;
}

void AJTSCharacter::SetCommunicatorFocusHeld(bool bHeld)
{
    if (bHeld != IsCommunicatorFocused() && (!bHeld || CanFocusCommunicator()))
        RequestCommunicatorFocus(bHeld);
}

void AJTSCharacter::RequestCommunicatorFocus(bool bRaised)
{
    SetLocalCommunicatorFocus(bRaised);
    ServerFocusCommunicator(bRaised, bFirstPersonView, ++CommunicatorFocusRequest);
}

void AJTSCharacter::ServerFocusCommunicator_Implementation(bool bRaised, bool bFirstPerson, uint16 Request)
{
    CommunicatorFocusRequest = Request;
    const bool bNewFocus = bRaised && CanFocusCommunicator();
    const bool bNewFirstPerson = bNewFocus && bFirstPerson;
    const bool bFocusModeChanged = bNewFocus != bCommunicatorFocus || bNewFirstPerson != bCommunicatorFocusFirstPerson;
    bCommunicatorFocusFirstPerson = bNewFirstPerson;
    if (bNewFocus != bCommunicatorFocus)
    {
        bCommunicatorFocus = bNewFocus;
        if (bCommunicatorFocus)
        {
            if (RangedWeaponComponent)
            {
                RangedWeaponComponent->StopFire();
                RangedWeaponComponent->StopAim();
            }
            if (MeleeComponent) MeleeComponent->StopAttack();
            if (InteractionComponent) InteractionComponent->CancelInteraction();
        }
    }
    if (bFocusModeChanged) ForceNetUpdate();
    if (IsLocallyControlled()) SetLocalCommunicatorFocus(bCommunicatorFocus);
    else if (Controller) ClientResolveCommunicatorFocus(bCommunicatorFocus, Request);
}

void AJTSCharacter::ClientResolveCommunicatorFocus_Implementation(bool bRaised, uint16 Request)
{
    if (!IsLocallyControlled() || Request != CommunicatorFocusRequest) return;
    SetLocalCommunicatorFocus(bRaised && CanFocusCommunicator());
}

void AJTSCharacter::SetLocalCommunicatorFocus(bool bRaised)
{
    if (bLocalCommunicatorFocus == bRaised) return;
    bLocalCommunicatorFocus = bRaised;
    if (!IsLocallyControlled()) return;
    ApplyCameraPitchLimits();
    if (!bRaised) return;
    if (bFirstPersonView && IsRealPlanetGameplayActive())
        UpdatePlanetCameraFrame(GetActivePlanetCameraUp(), 0.f, false);

    bInteractKeyHeld = false;
    CancelBoardingHold();
    CancelItemDiscardHold();
    if (InteractionComponent) InteractionComponent->CancelInteraction();
    if (RangedWeaponComponent)
    {
        RangedWeaponComponent->StopFire();
        RangedWeaponComponent->StopAim();
    }
    if (MeleeComponent) MeleeComponent->StopAttack();
}

namespace
{
const FQuat ScreenFacingPlayer = FRotator(0, 180, 0).Quaternion();

FVector RaisedGripOffset(const UStaticMesh& Tablet, bool bLeft)
{
    const FBox Bounds = Tablet.GetBoundingBox();
    const FVector Center = Bounds.GetCenter();
    const double Side = bLeft ? Bounds.Max.Y + .6 : Bounds.Min.Y - .6;
    return FVector(Bounds.Min.X + .8, Side, Center.Z - Bounds.GetExtent().Z * .46);
}

FTransform RaisedCommunicatorPose(const AJTSCharacter& Player)
{
    const FQuat Body = Player.GetActorQuat();
    const FVector ReachOffset(36, 0, -10);
    if (!Player.IsCommunicatorFocusedInFirstPerson())
    {
        // Orbit yaw stays free. Use the same gravity-relative pitch on the owner, server and observers.
        const double Tilt = FMath::Clamp(double(Player.GetAimPitch()) * .65, -40., 35.);
        const FQuat Wrist = FRotator(Tilt, 0., 0.).Quaternion();
        const FVector Reach = FRotator(Tilt * .4, 0., 0.).RotateVector(ReachOffset);
        return FTransform(Body * Wrist * ScreenFacingPlayer, Player.GetPawnViewLocation() + Body.RotateVector(Reach));
    }

    FVector Aim = Body.RotateVector(FRotator(Player.GetAimPitch(), 0, 0).Vector());
    if (Player.IsLocallyControlled() || Player.HasAuthority())
    {
        FVector Camera, Direction;
        if (const auto* View = Player.FindComponentByClass<UJTSRangedWeaponComponent>();
            View && View->GetCameraRay(Camera, Direction))
        {
            Aim = Direction;
        }
    }

    const FVector Right = FVector::CrossProduct(Player.GetActorUpVector(), Aim)
        .GetSafeNormal(UE_SMALL_NUMBER, Player.GetActorRightVector());
    const FQuat AimFrame = FRotationMatrix::MakeFromXY(Aim, Right).ToQuat();
    // Limit wrist travel as the player looks up or down, while keeping the glass square to aim.
    const float Pitch = FMath::Clamp(Body.UnrotateVector(Aim).Rotation().Pitch, -15.f, 15.f);
    const FVector Reach = FRotator(Pitch, 0, 0).RotateVector(ReachOffset);
    return FTransform(AimFrame * ScreenFacingPlayer, Player.GetPawnViewLocation() + Body.RotateVector(Reach));
}
}

bool AJTSCharacter::GetCommunicatorEmitter(FTransform& Emitter, float& HalfWidth) const
{
    const auto* Item = UJTSItemDefinitionLibrary::GetItemDefinition(this, EJTSItemId::PortableCommunicator);
    if (!Item || Item->HandScanEmitterHalfWidth <= 0.f) return false;
    const bool bThirdPersonScan = IsCommunicatorFocused() && !IsCommunicatorFocusedInFirstPerson();
    const FTransform Frame = !bThirdPersonScan && CommunicatorBody->GetStaticMesh() && CommunicatorBody->IsVisible()
        ? CommunicatorBody->GetComponentTransform() : RaisedCommunicatorPose(*this);
    Emitter = Item->HandScanEmitterTransform * Frame;
    HalfWidth = Item->HandScanEmitterHalfWidth * Emitter.GetScale3D().GetAbs().Y;
    return true;
}

FVector AJTSCharacter::CommunicatorGrip(bool bLeft) const
{
    FTransform Raised;
    if (GetRaisedCommunicatorGrip(bLeft, Raised))
    {
        if (bLeft || !CommunicatorBody->DoesSocketExist(TEXT("PalmGrip"))) return Raised.GetLocation();
        return FMath::Lerp(CommunicatorBody->GetSocketLocation(TEXT("PalmGrip")), Raised.GetLocation(), CommunicatorRaise);
    }
    const UStaticMesh* TabletMesh = CommunicatorBody->GetStaticMesh();
    if (!TabletMesh) return CommunicatorBody->GetComponentLocation();
    const FBox Local = TabletMesh->GetBoundingBox();
    const FVector Grip(0, bLeft ? Local.Max.Y : Local.Min.Y, Local.GetCenter().Z - Local.GetExtent().Z * .25);
    return CommunicatorBody->GetComponentTransform().TransformPosition(Grip);
}

bool AJTSCharacter::GetRaisedCommunicatorGrip(bool bLeft, FTransform& WorldTarget) const
{
    const UStaticMesh* Tablet = CommunicatorBody->GetStaticMesh();
    if (!Tablet || !CommunicatorBody->IsVisible()) return false;
    const FTransform& Frame = CommunicatorBody->GetComponentTransform();
    WorldTarget = FTransform(Frame.GetRotation(), Frame.TransformPosition(RaisedGripOffset(*Tablet, bLeft)));
    return true;
}

bool AJTSCharacter::GetCommunicatorPalmTarget(FTransform& WorldTarget) const
{
    if (!HasCommunicatorInHand() || !CommunicatorBody->IsVisible()
        || CommunicatorBody->GetAttachParent() == GetMesh() || !CommunicatorBody->DoesSocketExist(TEXT("PalmGrip")))
        return false;
    WorldTarget = CommunicatorBody->GetSocketTransform(TEXT("PalmGrip"));
    return true;
}

void AJTSCharacter::ReleaseCommunicatorCursor()
{
    if (CommunicatorPointer && CommunicatorPointer->IsActive())
    {
        const FVector OffGlass = CommunicatorScreen->GetComponentLocation() + CommunicatorScreen->GetRightVector() * 10000.0;
        FHitResult CancelHit(this, CommunicatorScreen, OffGlass, CommunicatorScreen->GetForwardVector());
        CancelHit.bBlockingHit = true;
        CancelHit.ImpactPoint = OffGlass;
        CommunicatorPointer->UpdateHit(CancelHit);
        CommunicatorPointer->ReleasePointerKey(EKeys::LeftMouseButton);
        CommunicatorPointer->Deactivate();
        if (auto* Widget = Cast<UJTSCommunicatorScreen>(CommunicatorScreen->GetUserWidgetObject()))
        {
            Widget->SetInteractive(false);
        }
    }
    PendingKeyAction = NAME_None;
    CommunicatorCursorOwner.Reset();
}

void AJTSCharacter::RestoreCommunicatorLens()
{
    if (!SavedCommunicatorLens.IsSet() || !FollowCamera) return;
    auto& Lens = FollowCamera->PostProcessSettings;
    Lens.bOverride_DepthOfFieldFocalDistance = SavedCommunicatorLens->bOverrideDistance;
    Lens.bOverride_DepthOfFieldFstop = SavedCommunicatorLens->bOverrideAperture;
    Lens.DepthOfFieldFocalDistance = SavedCommunicatorLens->Distance;
    Lens.DepthOfFieldFstop = SavedCommunicatorLens->Aperture;
    SavedCommunicatorLens.Reset();
}

void AJTSCharacter::UpdateCommunicatorPointer()
{
    if (!CommunicatorPointer->IsActive()) return;
    FHitResult Hit;
    auto* PC = CommunicatorCursorOwner.Get();
    FVector Origin, Direction;
    FVector2D Mouse;
    if (PC && CommunicatorScreen->IsVisible()
        && PC->GetMousePosition(Mouse.X, Mouse.Y)
        && PC->DeprojectScreenPositionToWorld(Mouse.X, Mouse.Y, Origin, Direction))
    {
        const FVector Normal = CommunicatorScreen->GetForwardVector();
        const double Incidence = FVector::DotProduct(Direction, Normal);
        if (Incidence < -UE_KINDA_SMALL_NUMBER)
        {
            const FVector Plane = CommunicatorScreen->GetComponentLocation();
            const double Distance = FVector::DotProduct(Plane - Origin, Normal) / Incidence;
            if (Distance >= 0)
            {
                const FVector Point = Origin + Direction * Distance;
                // Keep plane coordinates outside the panel during capture so drags can finish off-screen.
                Hit = FHitResult(this, CommunicatorScreen, Point, Normal);
                Hit.bBlockingHit = true;
                Hit.ImpactPoint = Hit.Location = Point;
            }
        }
    }
    CommunicatorPointer->UpdateHit(Hit);
}

void AJTSCharacter::RouteCommunicatorPointer(FKey Key, EInputEvent Event)
{
    if (Key == EKeys::MouseScrollUp || Key == EKeys::MouseScrollDown)
    {
        if (Event == IE_Pressed && CommunicatorPointer->IsActive())
        {
            UpdateCommunicatorPointer();
            CommunicatorPointer->ScrollWheel(Key == EKeys::MouseScrollUp ? 1.f : -1.f);
        }
        return;
    }
    if (Key == EKeys::LeftMouseButton)
    {
        if (CommunicatorPointer->IsActive())
        {
            if (Event == IE_Pressed || Event == IE_DoubleClick)
            {
                UpdateCommunicatorPointer();
                if (CommunicatorPointer->IsOverHitTestVisibleWidget())
                    CommunicatorPointer->PressPointerKey(Key);
            }
            else if (Event == IE_Released)
            {
                UpdateCommunicatorPointer();
                CommunicatorPointer->ReleasePointerKey(Key);
            }
        }
    }
}

void AJTSCharacter::UpdateCommunicator(float Delta)
{
    const bool bHeld = HasCommunicatorInHand();
    // The camera manager places the local tablet after the physics tick groups.
    // Evaluate the owner's grip after that placement, using this frame's view.
    if (bHeld && bFirstPersonView && IsLocallyControlled())
    {
        GetMesh()->SetTickGroup(TG_PostUpdateWork);
    }
    else if (CommunicatorBody->GetAttachParent() == FollowCamera
        && GetMesh()->PrimaryComponentTick.TickGroup == TG_PostUpdateWork)
    {
        const auto* MeshTemplate = CastChecked<USkeletalMeshComponent>(GetMesh()->GetArchetype());
        GetMesh()->SetTickGroup(MeshTemplate->PrimaryComponentTick.TickGroup);
    }
    if (HasAuthority() && bCommunicatorFocus && !CanFocusCommunicator())
    {
        ServerFocusCommunicator_Implementation(false, false, CommunicatorFocusRequest);
    }
    if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;

    auto* PC = Cast<AJTSPlayerController>(GetController());
    const bool bLocal = PC && PC->IsLocalController() && PC->GetPawn() == this;
    if (bLocal && bLocalCommunicatorFocus && !CanFocusCommunicator()) RequestCommunicatorFocus(false);
    const bool bFocus = bHeld && IsCommunicatorFocused();
    const bool bEye = bLocal && bFirstPersonView && PC->GetViewTarget() == this;
    // Both docks extract the device from the replicated slots. The same display follows the glass between the belt and hand.
    const bool bStow = !bHeld && !bEye && InventoryComponent && GetMesh()->IsVisible()
        && InventoryComponent->GetItemCount(EJTSItemId::PortableCommunicator) > 0
        && GetMesh()->DoesSocketExist(TEXT("CommunicatorClip"));
    if (bStow && !StowedCommunicator->GetStaticMesh())
    {
        if (const auto* Item = UJTSItemDefinitionLibrary::GetItemDefinition(this, EJTSItemId::PortableCommunicator))
            StowedCommunicator->SetStaticMesh(Item->HeldPresentation.Mesh);
    }
    if (StowedCommunicator->IsVisible() != bStow) StowedCommunicator->SetVisibility(bStow);
    const bool bUsePointer = bHeld && bEye && PC->IsAltCursorHeld();
    if (!bUsePointer) ReleaseCommunicatorCursor();

    if (!bHeld)
    {
        if (CommunicatorBody->IsVisible()) CommunicatorBody->SetVisibility(false);
        if (!bStow && !CommunicatorScreen->IsVisible() && !SavedCommunicatorLens.IsSet()) return;
        CommunicatorTransition = CommunicatorRaise = 0.f;
        if (SavedCommunicatorLens.IsSet()) RestoreCommunicatorLens();
    }
    else if (!CommunicatorBody->IsVisible() || !CommunicatorBody->GetStaticMesh())
    {
        const auto* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, EJTSItemId::PortableCommunicator);
        if (Definition && Definition->HeldPresentation.Mesh)
        {
            CommunicatorBody->SetStaticMesh(Definition->HeldPresentation.Mesh);
            CommunicatorBody->SetVisibility(true);
        }
        else if (bLocal && bFocus) RequestCommunicatorFocus(false);
    }

    UStaticMeshComponent* Shell = bHeld ? CommunicatorBody.Get() : StowedCommunicator.Get();
    static const FName GlassSocket(TEXT("DisplaySurface"));
    if (!Shell->IsVisible() || !Shell->GetStaticMesh())
    {
        if (CommunicatorScreen->IsVisible()) CommunicatorScreen->SetVisibility(false);
        if (CommunicatorScreen->IsComponentTickEnabled()) CommunicatorScreen->SetComponentTickEnabled(false);
        CommunicatorLampUnread.Reset();
        return;
    }
    if (CommunicatorScreen->GetAttachParent() != Shell || CommunicatorScreen->GetAttachSocketName() != GlassSocket)
    {
        if (!Shell->DoesSocketExist(GlassSocket))
        {
            CommunicatorScreen->SetVisibility(false);
            return;
        }
        // Preserve the raster-to-glass ratio while inheriting the clip's smaller scale.
        const FAttachmentTransformRules Mount(EAttachmentRule::SnapToTarget, EAttachmentRule::SnapToTarget,
            EAttachmentRule::KeepRelative, false);
        CommunicatorScreen->AttachToComponent(Shell, Mount, GlassSocket);
        CommunicatorLampUnread.Reset();
    }
    // Automatic widget ticking can go dormant while the holstered component is invisible.
    if (!CommunicatorScreen->IsVisible() || !CommunicatorScreen->IsComponentTickEnabled())
    {
        CommunicatorScreen->SetVisibility(true);
        CommunicatorScreen->SetComponentTickEnabled(true);
        CommunicatorScreen->RequestRenderUpdate();
    }
    if (bLocal) CommunicatorScreen->SetOwnerPlayer(PC->GetLocalPlayer());
    if (!CommunicatorScreen->GetUserWidgetObject()) CommunicatorScreen->InitWidget();
    if (auto* Widget = Cast<UJTSCommunicatorScreen>(CommunicatorScreen->GetUserWidgetObject()))
    {
        Widget->SetMapViewer(this);
        if (bLocal && Widget->GetOwningPlayer() != PC) Widget->SetOwningPlayer(PC);
        Widget->SetInteractive(bUsePointer);
        if (bLocal)
        {
            const bool bUnread = Widget->HasUnreadIntel();
            if (!CommunicatorLampUnread.IsSet() || CommunicatorLampUnread.GetValue() != bUnread)
            {
                Shell->SetVectorParameterValueOnMaterials(TEXT("IndicatorColor"),
                    bUnread ? FVector(.95,.32,.09) : FVector(.06,.47,.64));
                CommunicatorLampUnread = bUnread;
            }
        }
    }
    // The stowed screen remains a live read-only view. Only a held device can aim or take input.
    if (!bHeld) return;

    if (bUsePointer && !CommunicatorPointer->IsActive())
    {
        const auto* LocalPlayer = PC->GetLocalPlayer();
        CommunicatorCursorOwner = PC;
        const int32 ViewportInstance = FMath::Max(0, GetWorld()->GetOutermost()->GetPIEInstanceID());
        const int32 LocalIndex = LocalPlayer ? FMath::Clamp(LocalPlayer->GetControllerId(), 0, 3) : 0;
        CommunicatorPointer->VirtualUserIndex = 16 + 4 * ViewportInstance + LocalIndex;
        CommunicatorPointer->Activate();
        CommunicatorPointer->SetComponentTickEnabled(false);
    }

    const float Step = Delta / FMath::Max(.01f, CommunicatorTransitionSeconds);
    // An immediate scan must use the fully raised pose on its first sample.
    CommunicatorTransition = bFocus && HandScanner && HandScanner->IsScanning() ? 1.f
        : FMath::Clamp(CommunicatorTransition + (bFocus ? Step : -Step), 0.f, 1.f);
    CommunicatorRaise = CommunicatorTransitionCurve && CommunicatorTransition > 0.f && CommunicatorTransition < 1.f
        ? FMath::Clamp(CommunicatorTransitionCurve->GetFloatValue(CommunicatorTransition), 0.f, 1.f)
        : FMath::SmoothStep(0.f, 1.f, CommunicatorTransition);

    const bool bHasPalm = GetMesh()->DoesSocketExist(TEXT("GripSocket_R"));
    const auto* Grip = CommunicatorBody->GetStaticMesh() ? CommunicatorBody->GetStaticMesh()->FindSocket(TEXT("PalmGrip")) : nullptr;
    const bool bInPalm = !bEye && Grip && bHasPalm && CommunicatorTransition <= 0.f;
    USceneComponent* Parent = bInPalm ? static_cast<USceneComponent*>(GetMesh()) : bEye ? static_cast<USceneComponent*>(FollowCamera.Get()) : GetRootComponent();
    const FName Socket = bInPalm ? FName(TEXT("GripSocket_R")) : NAME_None;
    if (CommunicatorBody->GetAttachParent() != Parent || CommunicatorBody->GetAttachSocketName() != Socket)
        CommunicatorBody->AttachToComponent(Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);

    if (bInPalm)
    {
        CommunicatorBody->SetRelativeTransform(FTransform(Grip->RelativeRotation, Grip->RelativeLocation).Inverse());
    }
    else if (!bEye)
    {
        const FQuat Frame = GetActorQuat();
        const FName ChestBone = GetMesh()->DoesSocketExist(TEXT("spine_03")) ? TEXT("spine_03") : TEXT("Chest");
        const FVector Chest = GetMesh()->GetSocketLocation(ChestBone);
        const FVector Carry = Chest + Frame.RotateVector(FVector(31, 21, -12));
        const FTransform Raised = RaisedCommunicatorPose(*this);
        const FVector Read = Raised.GetLocation();
        const FQuat WorldTilt = FQuat::Slerp(Frame * CommunicatorAngledTilt.Quaternion(), Raised.GetRotation(), CommunicatorRaise);
        CommunicatorBody->SetWorldTransform(FTransform(WorldTilt, FMath::Lerp(Carry, Read, CommunicatorRaise)));
    }
    if (bEye && bCommunicatorDepthOfField && CommunicatorRaise > UE_KINDA_SMALL_NUMBER)
    {
        auto& Lens = FollowCamera->PostProcessSettings;
        if (!SavedCommunicatorLens.IsSet())
            SavedCommunicatorLens.Emplace(FCommunicatorLens{Lens.DepthOfFieldFocalDistance, Lens.DepthOfFieldFstop,
                bool(Lens.bOverride_DepthOfFieldFocalDistance), bool(Lens.bOverride_DepthOfFieldFstop)});
        Lens.bOverride_DepthOfFieldFocalDistance = true;
        Lens.bOverride_DepthOfFieldFstop = true;
        const float ScreenDistance = FVector::DotProduct(CommunicatorScreen->GetComponentLocation() -
            FollowCamera->GetComponentLocation(), FollowCamera->GetForwardVector());
        Lens.DepthOfFieldFocalDistance = FMath::Max(1.f, ScreenDistance);
        Lens.DepthOfFieldFstop = FMath::Lerp(32.f, CommunicatorAperture, CommunicatorRaise);
    }
    else RestoreCommunicatorLens();
}

void AJTSCharacter::UpdateCommunicatorView(const APlayerController& PC)
{
    if (!bFirstPersonView || CommunicatorBody->GetAttachParent() != FollowCamera
        || !CommunicatorScreen->IsVisible() || !CommunicatorBody->GetStaticMesh()) return;
    // Movement, skeletal animation and camera modifiers have all finished for this view.
    const FQuat Tilt = FQuat::Slerp(CommunicatorAngledTilt.Quaternion(), ScreenFacingPlayer, CommunicatorRaise);
    const FBox MeshBounds = CommunicatorBody->GetStaticMesh()->GetBoundingBox();
    const FVector2D Center = FMath::Lerp(CommunicatorCarryScreenCenter, FVector2D(.5, .5), CommunicatorRaise);
    const FVector2D Size = FMath::Lerp(CommunicatorCarryScreenSize, FVector2D(.94, .92), CommunicatorRaise);
    const ULocalPlayer* LocalPlayer = PC.GetLocalPlayer();
    FSceneViewProjectionData Projection;
    const bool bHasProjection = LocalPlayer && LocalPlayer->ViewportClient && LocalPlayer->ViewportClient->Viewport
        && LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection);
    const double ProjX = bHasProjection ? Projection.ProjectionMatrix.M[0][0] : 1.;
    const double ProjY = bHasProjection ? Projection.ProjectionMatrix.M[1][1] : 16. / 9.;
    const double AimY = (2. * Center.X - 1.) / ProjX;
    const double AimZ = (1. - 2. * Center.Y) / ProjY;
    const double NearLimit = (bHasProjection ? Projection.GetNearPlaneFromProjectionMatrix() : GNearClippingPlane)
        + CommunicatorClipClearance;
    FVector Samples[9];
    Samples[8] = Tilt.RotateVector(MeshBounds.GetCenter());
    double MinCornerX = Samples[8].X;
    double Depth = 0.;
    // Fit each tilted corner in the requested rectangle, including off-axis perspective.
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector P = Tilt.RotateVector(FVector(
            (Corner & 1) ? MeshBounds.Max.X : MeshBounds.Min.X,
            (Corner & 2) ? MeshBounds.Max.Y : MeshBounds.Min.Y,
            (Corner & 4) ? MeshBounds.Max.Z : MeshBounds.Min.Z));
        Samples[Corner] = P;
        MinCornerX = FMath::Min(MinCornerX, P.X);
        Depth = FMath::Max(Depth, FMath::Abs(P.Y - AimY * P.X) * ProjX / FMath::Max(.05, Size.X) - P.X);
        Depth = FMath::Max(Depth, FMath::Abs(P.Z - AimZ * P.X) * ProjY / FMath::Max(.05, Size.Y) - P.X);
    }
    Depth = FMath::Max(Depth, NearLimit + 1. - MinCornerX);
    const FVector Offset(Depth, Depth * AimY, Depth * AimZ);
    const double ClosestDepth = Depth + MinCornerX;
    FVector Eye;
    FRotator ViewRotation;
    PC.GetPlayerViewPoint(Eye, ViewRotation);
    const FQuat Frame = ViewRotation.Quaternion();
    float Scale = 1.f;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(CommunicatorClearance), false, this);
    // Pull the body and its screen toward the optical center together, preserving their projected footprint.
    for (const FVector& Sample : Samples)
    {
        const FVector Point = Offset + Sample;
        FHitResult Wall;
        if (GetWorld()->LineTraceSingleByChannel(Wall, Eye, Eye + Frame.RotateVector(Point), ECC_Camera, Query))
        {
            const float Margin = CommunicatorClipClearance / FMath::Max(1.f, float(Point.Size()));
            Scale = FMath::Min(Scale, Wall.Time - Margin);
        }
    }
    // Scaling about the eye changes reach without changing the projected screen rectangle.
    // Keep both wrists inside their arm span while the torso follows the locomotion pose.
    const auto LimitToArm = [&](bool bLeft, const FVector& LocalGrip)
    {
        const auto* Mesh = GetMesh();
        const FName ShoulderBone = bLeft ? TEXT("upperarm_l") : TEXT("upperarm_r");
        const auto* Palm = Mesh->GetSocketByName(bLeft ? TEXT("GripSocket_L") : TEXT("GripSocket_R"));
        if (!Palm || !Mesh->DoesSocketExist(ShoulderBone)) return;
        const FVector Shoulder = Mesh->GetSocketLocation(ShoulderBone);
        const FVector Elbow = Mesh->GetSocketLocation(bLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r"));
        const FVector Wrist = Mesh->GetSocketLocation(Palm->BoneName);
        // Reserve the glove offset and a few cm for the approaching animation frame.
        const double Reach = FVector::Distance(Shoulder, Elbow) + FVector::Distance(Elbow, Wrist)
            - Palm->RelativeLocation.Size() * Mesh->GetComponentScale().GetAbsMax() - 3.;
        const FVector Ray = Frame.RotateVector(Offset + Tilt.RotateVector(LocalGrip));
        const FVector FromShoulder = Eye - Shoulder;
        const double A = Ray.SizeSquared();
        const double B = FVector::DotProduct(FromShoulder, Ray);
        const double Disc = B * B - A * (FromShoulder.SizeSquared() - Reach * Reach);
        if (A > UE_SMALL_NUMBER && Reach > 0.)
            Scale = FMath::Min(Scale, float((-B + FMath::Sqrt(FMath::Max(0., Disc))) / A));
    };
    const UStaticMesh& Tablet = *CommunicatorBody->GetStaticMesh();
    if (const auto* Grip = Tablet.FindSocket(TEXT("PalmGrip")))
        LimitToArm(false, FMath::Lerp(Grip->RelativeLocation, RaisedGripOffset(Tablet, false), CommunicatorRaise));
    if (CommunicatorRaise > UE_KINDA_SMALL_NUMBER)
        LimitToArm(true, RaisedGripOffset(Tablet, true));
    const float MinScale = NearLimit / ClosestDepth;
    Scale = FMath::Clamp(Scale, FMath::Min(MinScale, 1.f), 1.f);
    CommunicatorBody->SetWorldTransform(FTransform(Frame * Tilt, Eye + Frame.RotateVector(Offset * Scale), FVector(Scale)));
    UpdateCommunicatorPointer();
}
void AJTSCharacter::StowCommunicatorsOnDeparture()
{
    if (!HasAuthority() || !GetWorld() || GetWorld()->bIsTearingDown || !InventoryComponent) return;
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    auto* Ship = State ? State->GetActiveSpacecraft() : nullptr;
    if (!IsValid(Ship)) Ship = GetBoardedSpacecraft();
    if (!IsValid(Ship)) return;
    auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    for (int32 Slot = 0; Slot < InventoryComponent->GetItemSlots().Num(); ++Slot)
    {
        const auto Item = InventoryComponent->GetItemAtSlot(Slot);
        if (Item.ItemId != EJTSItemId::PortableCommunicator || Item.IsEmpty()) continue;
        for (TActorIterator<AJTSPortableCredentialDock> Dock(GetWorld()); Dock; ++Dock)
        {
            const int32 Index = Dock->GetRackSlot();
            if (Index < 0 || !IsValid(Dock->GetOwner()) || Dock->GetOwner()->GetOwner() != Ship) continue;
            if (!Dock->RecoverInventoryDevice(InventoryComponent, Slot)) continue;
            if (Expedition)
            {
                auto& Snapshot = Expedition->GetMutableSnapshot();
                for (auto& Member : Snapshot.Players)
                    for (auto& Entry : Member.ItemInventory)
                        if (Entry.InstanceId == Item.InstanceId) Entry.Clear();
                if (Snapshot.CommunicatorSlots.IsValidIndex(Index))
                    Snapshot.CommunicatorSlots[Index] = Dock->GetDockedItem();
                Expedition->RequestSave();
            }
            break;
        }
    }
}
