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
#include "SceneView.h"
#include "UObject/Package.h"
#include "Widgets/SViewport.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSStaminaComponent.h"
#include "space/Components/JTSStellarWeaponComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSPortableCredentialDock.h"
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

void AJTSCharacter::InitializeCommunicatorInput()
{
    const auto* Config = GetDefault<UJTSCommunicatorArchive>();
    InspectAction = Config->FocusAction.LoadSynchronous();
    if (const auto* Mapping = Config->FocusMapping.LoadSynchronous())
    {
        CommunicatorMapping = DuplicateObject(Mapping, this);
    }
    else
    {
        CommunicatorMapping = NewObject<UInputMappingContext>(this, TEXT("CommunicatorMapping"), RF_Transient);
    }
    if (!InspectAction)
    {
        InspectAction = NewObject<UInputAction>(this, TEXT("IA_CommunicatorFocus"), RF_Transient);
    }
    if (!CommunicatorMapping->GetMappings().ContainsByPredicate(
        [this](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Action == InspectAction; }))
    {
        CommunicatorMapping->MapKey(InspectAction, EKeys::LeftAlt);
    }
    RestoreTerminalKeys();
}

FKey AJTSCharacter::GetCommunicatorKey() const
{
    return GetTerminalActionKey(TEXT("Inspect"));
}

UInputAction* AJTSCharacter::FindTerminalAction(FName Id) const
{
    if (Id == "Inspect") return InspectAction;
    if (Id == "Interact") return InteractAction;
    if (Id == "Equip") return EquipAction;
    if (Id == "Reload") return ReloadAction;
    return nullptr;
}

FKey AJTSCharacter::GetTerminalActionKey(FName Id) const
{
    if (Id == "Inspect" && CommunicatorMapping)
    {
        for (const auto& Mapping : CommunicatorMapping->GetMappings())
        {
            if (Mapping.Action == InspectAction) return Mapping.Key;
        }
    }
    const auto* Local = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
    if (Local && Local->Profile)
    {
        if (const auto* Key = Local->Profile->ActionKeys.Find(Id)) return *Key;
    }
    if (Id == "Inspect") return EKeys::LeftAlt;
    if (Id == "Interact") return EKeys::E;
    if (Id == "Equip") return EKeys::F;
    return EKeys::T;
}

void AJTSCharacter::RestoreTerminalKeys()
{
    const auto* Local = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
    if (!Local || !Local->Profile || !InputMappingContext || !CommunicatorMapping) return;
    for (FName Id : {FName("Inspect"), FName("Interact"), FName("Equip"), FName("Reload")})
    {
        auto* Action = FindTerminalAction(Id);
        const FKey* Key = Local->Profile->ActionKeys.Find(Id);
        if (!Action || !Key) continue;
        UInputMappingContext* Mapping = Id == "Inspect" ? CommunicatorMapping.Get() : InputMappingContext.Get();
        Mapping->UnmapAllKeysFromAction(Action);
        Mapping->MapKey(Action, *Key);
    }
}

bool AJTSCharacter::CaptureTerminalKey(FKey Key)
{
    if (PendingKeyAction.IsNone() || !InputMappingContext || !CommunicatorMapping) return false;
    if (Key == EKeys::Escape || Key == EKeys::RightMouseButton)
    {
        PendingKeyAction = NAME_None;
        return true;
    }
    if (Key.IsMouseButton() || Key == EKeys::MouseX || Key == EKeys::MouseY) return false;

    const FString KeyName = Key.GetFName().ToString();
    if (KeyName.Len() != 1 || !FChar::IsAlpha(KeyName[0]) || Key == EKeys::I) return true;
    const auto* Action = FindTerminalAction(PendingKeyAction);
    for (const auto* Context : {InputMappingContext.Get(), CommunicatorMapping.Get()})
    {
        for (const auto& Mapping : Context->GetMappings())
        {
            if (Mapping.Key == Key && Mapping.Action != Action) return true;
        }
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

bool AJTSCharacter::CanPassCommunicatorKey(FKey Key) const
{
    if (CommunicatorMapping && CommunicatorMapping->GetMappings().ContainsByPredicate(
        [this, Key](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Key == Key && Mapping.Action == InspectAction; }))
    {
        return true;
    }
    if (!InputMappingContext) return false;
    for (const auto& Mapping : InputMappingContext->GetMappings())
    {
        if (Mapping.Key != Key) continue;
        const auto* Action = Mapping.Action.Get();
        if (Action == PreviousQuickbarPageAction || Action == NextQuickbarPageAction
            || QuickbarSlotActions.ContainsByPredicate([Action](const auto& SlotAction) { return SlotAction == Action; }))
        {
            return true;
        }
        if (bAllowMovementWhileFocused && (Action == MoveForwardAction || Action == MoveRightAction)) return true;
    }
    return false;
}

void AJTSCharacter::SetCommunicatorFocusHeld(bool bHeld)
{
    if (bHeld != IsCommunicatorFocused() && (!bHeld || CanFocusCommunicator()))
        RequestCommunicatorFocus(bHeld);
}

void AJTSCharacter::RequestCommunicatorFocus(bool bRaised)
{
    SetLocalCommunicatorFocus(bRaised);
    ServerFocusCommunicator(bRaised, ++CommunicatorFocusRequest);
}

void AJTSCharacter::ServerFocusCommunicator_Implementation(bool bRaised, uint16 Request)
{
    CommunicatorFocusRequest = Request;
    const bool bNewFocus = bRaised && CanFocusCommunicator();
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
        ForceNetUpdate();
    }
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
    bLocalCommunicatorFocus = bRaised;
    if (!bRaised) ReleaseCommunicatorCursor();
}

namespace
{
FTransform RaisedCommunicatorPose(const AJTSCharacter& Player)
{
    const FTransform Frame(Player.GetActorQuat(), Player.GetPawnViewLocation());
    FVector Camera, Direction;
    const auto* View = Player.FindComponentByClass<UJTSRangedWeaponComponent>();
    const FVector LocalAim = View && View->GetCameraRay(Camera, Direction)
        ? Frame.InverseTransformVectorNoScale(Direction) : FVector::ForwardVector;
    const float Pitch = FMath::Clamp(LocalAim.Rotation().Pitch, -35.f, 35.f);
    const FTransform WristPitch(FRotator(Pitch, 0, 0));
    return FTransform(FRotator(15, 180, 0), FVector(36, 0, -10)) * WristPitch * Frame;
}
}

bool AJTSCharacter::GetCommunicatorEmitter(FVector& Origin, float& HalfWidth) const
{
    const auto* Item = UJTSItemDefinitionLibrary::GetItemDefinition(this, EJTSItemId::PortableCommunicator);
    if (!Item || Item->HandScanEmitterHalfWidth <= 0.f) return false;
    const FTransform Frame = CommunicatorBody->GetStaticMesh() && CommunicatorBody->IsVisible()
        ? CommunicatorBody->GetComponentTransform() : RaisedCommunicatorPose(*this);
    Origin = Frame.TransformPosition(Item->HandScanEmitterTransform.GetLocation());
    HalfWidth = Item->HandScanEmitterHalfWidth * Frame.GetScale3D().GetAbs().Y;
    return true;
}

FVector AJTSCharacter::CommunicatorGrip(bool bLeft) const
{
    if (!bLeft && CommunicatorBody->DoesSocketExist(TEXT("PalmGrip")))
        return CommunicatorBody->GetSocketLocation(TEXT("PalmGrip"));
    const UStaticMesh* TabletMesh = CommunicatorBody->GetStaticMesh();
    if (!TabletMesh) return CommunicatorBody->GetComponentLocation();
    const FBox Local = TabletMesh->GetBoundingBox();
    const FVector Grip(0, bLeft ? Local.Max.Y : Local.Min.Y, Local.GetCenter().Z - Local.GetExtent().Z * .25);
    return CommunicatorBody->GetComponentTransform().TransformPosition(Grip);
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
    auto* PC = CommunicatorCursorOwner.Get();
    if (CommunicatorPointer && CommunicatorPointer->IsActive())
    {
        const FVector OffGlass = CommunicatorScreen->GetComponentLocation() + CommunicatorScreen->GetRightVector() * 10000.0;
        FHitResult CancelHit(this, CommunicatorScreen, OffGlass, CommunicatorScreen->GetForwardVector());
        CancelHit.bBlockingHit = true;
        CancelHit.ImpactPoint = OffGlass;
        CommunicatorPointer->UpdateHit(CancelHit);
        CommunicatorPointer->ReleasePointerKey(EKeys::LeftMouseButton);
        CommunicatorPointer->Deactivate();
    }
    if (PC)
    {
        PC->SetIgnoreLookInput(false);
        if (bCommunicatorMoveLock) PC->SetIgnoreMoveInput(false);
        PC->CurrentMouseCursor = SavedCommunicatorCursor;
        PC->bShowMouseCursor = false;
        if (GetWorld() && !GetWorld()->bIsTearingDown && PC->IsLocalController() && !PC->IsActorBeingDestroyed())
        {
            PC->SetInputMode(FInputModeGameOnly());
            PC->RestoreGameplayInputAfterModal();
        }
        if (auto* Widget = Cast<UJTSCommunicatorScreen>(CommunicatorScreen->GetUserWidgetObject()))
        {
            Widget->SetInteractive(false);
        }
    }
    PendingKeyAction = NAME_None;
    bCommunicatorMoveLock = false;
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
    if (PC && CommunicatorTransition >= .92f && CommunicatorScreen->IsVisible()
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
                if (CommunicatorTransition >= .92f && CommunicatorPointer->IsOverHitTestVisibleWidget())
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
        ServerFocusCommunicator_Implementation(false, CommunicatorFocusRequest);
    }
    if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;

    auto* PC = Cast<AJTSPlayerController>(GetController());
    const bool bLocal = PC && PC->IsLocalController() && PC->GetPawn() == this;
    if (bLocal && bLocalCommunicatorFocus && !CanFocusCommunicator()) RequestCommunicatorFocus(false);
    const bool bFocus = bHeld && IsCommunicatorFocused();
    if (!bLocal || !bFocus || !bFirstPersonView) ReleaseCommunicatorCursor();

    if (!bHeld)
    {
        if (!CommunicatorBody->IsVisible() && !SavedCommunicatorLens.IsSet()) return;
        CommunicatorBody->SetVisibility(false, true);
        CommunicatorLampUnread.Reset();
        CommunicatorTransition = CommunicatorRaise = 0.f;
        RestoreCommunicatorLens();
        return;
    }

    if (!CommunicatorBody->IsVisible() || !CommunicatorBody->GetStaticMesh())
    {
        const auto* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, EJTSItemId::PortableCommunicator);
        if (!Definition || !Definition->HeldPresentation.Mesh)
        {
            if (bLocal && bFocus) RequestCommunicatorFocus(false);
            return;
        }
        CommunicatorBody->SetStaticMesh(Definition->HeldPresentation.Mesh);
        CommunicatorBody->SetVisibility(true);
        // Mount the interactive plane on the same authored glass surface as the shell.
        if (CommunicatorBody->DoesSocketExist(TEXT("DisplaySurface")))
            CommunicatorScreen->AttachToComponent(CommunicatorBody,
                FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("DisplaySurface"));
    }

    if (bFocus && bLocal && bFirstPersonView && !CommunicatorCursorOwner.IsValid())
    {
        const auto* LocalPlayer = PC->GetLocalPlayer();
        CommunicatorScreen->SetOwnerPlayer(PC->GetLocalPlayer());
        CommunicatorScreen->InitWidget();
        if (!CommunicatorScreen->GetUserWidgetObject())
        {
            RequestCommunicatorFocus(false);
            return;
        }
        CommunicatorCursorOwner = PC;
        bSprintInputActive = false;
        if (StaminaComponent) StaminaComponent->SetSprintRequested(false);
        if (!HasAuthority()) ServerSetSprintIntent(false);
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
        bCommunicatorMoveLock = !bAllowMovementWhileFocused;
        if (bCommunicatorMoveLock)
        {
            GetCharacterMovement()->StopMovementImmediately();
            PC->SetIgnoreMoveInput(true);
        }
        PC->SetIgnoreLookInput(true);
        SavedCommunicatorCursor = PC->CurrentMouseCursor;
        PC->CurrentMouseCursor = EMouseCursor::Crosshairs;
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
        if (LocalPlayer && LocalPlayer->ViewportClient)
            Mode.SetWidgetToFocus(LocalPlayer->ViewportClient->GetGameViewportWidget());
        PC->SetInputMode(Mode);
        PC->bShowMouseCursor = true;
        int32 ViewWidth = 0, ViewHeight = 0;
        PC->GetViewportSize(ViewWidth, ViewHeight);
        if (ViewWidth > 0 && ViewHeight > 0) PC->SetMouseLocation(ViewWidth / 2, ViewHeight / 2);
        const int32 ViewportInstance = FMath::Max(0, GetWorld()->GetOutermost()->GetPIEInstanceID());
        const int32 LocalIndex = LocalPlayer ? FMath::Clamp(LocalPlayer->GetControllerId(), 0, 3) : 0;
        CommunicatorPointer->VirtualUserIndex = 16 + 4 * ViewportInstance + LocalIndex;
        CommunicatorPointer->Activate();
        CommunicatorPointer->SetComponentTickEnabled(false);
    }

    const float Step = Delta / FMath::Max(.01f, CommunicatorTransitionSeconds);
    CommunicatorTransition = FMath::Clamp(CommunicatorTransition + (bFocus ? Step : -Step), 0.f, 1.f);
    CommunicatorRaise = CommunicatorTransitionCurve && CommunicatorTransition > 0.f && CommunicatorTransition < 1.f
        ? FMath::Clamp(CommunicatorTransitionCurve->GetFloatValue(CommunicatorTransition), 0.f, 1.f)
        : FMath::SmoothStep(0.f, 1.f, CommunicatorTransition);

    const bool bHasPalm = GetMesh()->DoesSocketExist(TEXT("GripSocket_R"));
    const bool bEye = bLocal && bFirstPersonView;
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
        Widget->SetInteractive(bEye && bFocus && CommunicatorTransition >= .92f);
        if (bLocal)
        {
            const bool bUnread = Widget->HasUnreadIntel();
            if (!CommunicatorLampUnread.IsSet() || CommunicatorLampUnread.GetValue() != bUnread)
            {
                CommunicatorBody->SetVectorParameterValueOnMaterials(TEXT("IndicatorColor"),
                    bUnread ? FVector(.95,.32,.09) : FVector(.06,.47,.64));
                CommunicatorLampUnread = bUnread;
            }
        }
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
    const FQuat Tilt = FQuat::Slerp(CommunicatorAngledTilt.Quaternion(), FRotator(0, 180, 0).Quaternion(), CommunicatorRaise);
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
    if (const auto* Grip = CommunicatorBody->GetStaticMesh()->FindSocket(TEXT("PalmGrip")))
        LimitToArm(false, Grip->RelativeLocation);
    if (CommunicatorRaise > UE_KINDA_SMALL_NUMBER)
    {
        const FVector LeftGrip(0., MeshBounds.Max.Y, MeshBounds.GetCenter().Z - MeshBounds.GetExtent().Z * .25);
        LimitToArm(true, LeftGrip);
    }
    const float MinScale = NearLimit / ClosestDepth;
    Scale = FMath::Clamp(Scale, FMath::Min(MinScale, 1.f), 1.f);
    CommunicatorBody->SetWorldTransform(FTransform(Frame * Tilt, Eye + Frame.RotateVector(Offset * Scale), FVector(Scale)));
    UpdateCommunicatorPointer();
}
void AJTSCharacter::StowCommunicatorsOnDeparture()
{
    if(!HasAuthority() || !GetWorld() || GetWorld()->bIsTearingDown || !InventoryComponent) return;
    auto* Expedition=GetGameInstance()?GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>():nullptr;
    for(int32 Slot=0;Slot<InventoryComponent->GetItemSlots().Num();++Slot)
    {
        const auto Item=InventoryComponent->GetItemAtSlot(Slot);
        if(Item.ItemId!=EJTSItemId::PortableCommunicator) continue;
        for(TActorIterator<AJTSPortableCredentialDock> Dock(GetWorld());Dock;++Dock)
        {
            if(!Dock->RecoverInventoryDevice(InventoryComponent,Slot)) continue;
            if(Expedition)
            {
                auto& Snapshot=Expedition->GetMutableSnapshot();
                for(auto& Member:Snapshot.Players)
                    for(auto& Entry:Member.ItemInventory)
                        if(Entry.InstanceId==Item.InstanceId) Entry.Clear();
                if(Snapshot.CommunicatorSlots.IsValidIndex(Dock->GetRackSlot()))
                    Snapshot.CommunicatorSlots[Dock->GetRackSlot()]=Item;
            }
            break;
        }
    }
}
