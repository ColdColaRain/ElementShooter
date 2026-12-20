// Fill out your copyright notice in the Description page of Project Settings.


#include "Character/LumineAnimInstance.h"

#include "Character/Lumine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Weapon/Weapon.h"

void ULumineAminInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	
	Lumine = Cast<ALumine>(TryGetPawnOwner());
	
}

void ULumineAminInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	
	if (Lumine == nullptr)
	{
		Lumine = Cast<ALumine>(TryGetPawnOwner());
	}
	if (!IsValid(Lumine)) return;
	
	FVector Velocity = Lumine->GetVelocity();
	Speed = Velocity.Size2D();
	
	bIsInAir = Lumine->GetCharacterMovement()->IsFalling();
	bWantsToJump = Lumine->bWantToJump();
	bIsAccelerating = Lumine->GetCharacterMovement()->GetCurrentAcceleration().Size() > 0.f;
	bWeaponEquipped = Lumine->bIsWeaponEquipped(); 
	EquippedWeapon = Lumine->GetEquippedWeapon();
	bIsCrouching = Lumine->bIsCrouched;
	bIsAiming = Lumine->bIsWeaponAiming();
	bMuzzleBlocked = Lumine->bIsMuzzleBlocked();
	TurningInPlace = Lumine->GetTurningState();
	bRotateRootBone = Lumine->bRootBoneRotate();
	bIsEliminated = Lumine->bEliminated();
	bUseFABRIK = Lumine->GetCombatState() != ECombatState::ECS_Reloading;
	bUseAimOffsets = Lumine->GetCombatState() != ECombatState::ECS_Reloading;
	bIsPlantingBomb = Lumine->GetCombatState() == ECombatState::ECS_BombPlanting;
	bIsDefusingBomb = Lumine->GetCombatState() == ECombatState::ECS_BombDefusing;
	
	
	// 扫射时候的偏移
	FRotator AimRotation = Lumine->GetBaseAimRotation();
	FRotator MovementRotation = UKismetMathLibrary::MakeRotFromX(Lumine->GetVelocity()); 
	FRotator DeltaRotTarget = UKismetMathLibrary::NormalizedDeltaRotator(MovementRotation, AimRotation);
	DeltaRotation = FMath::RInterpTo(DeltaRotation, DeltaRotTarget, DeltaSeconds, 6.f);
	YawOffset = DeltaRotation.Yaw;
	
	// 设置倾斜：根据角色这一帧相比上一帧转了多少 Yaw，做平滑插值，算出倾斜量
	CharacterRotationLastFrame = CharacterRotation;
	CharacterRotation = Lumine->GetActorRotation();
	const FRotator Delta = UKismetMathLibrary::NormalizedDeltaRotator(CharacterRotation, CharacterRotationLastFrame);
	const float Target =  Delta.Yaw / DeltaSeconds;
	const float Interp = FMath::FInterpTo(Lean, Target, DeltaSeconds, 6.f);
	Lean = FMath::Clamp(Interp, -90.f, 90.f);
	
	AO_Yaw = Lumine->GetAO_Yaw();
	AO_Pitch = Lumine->GetAO_Pitch();
	
	if (bWeaponEquipped && EquippedWeapon && EquippedWeapon->GetWeaponMesh() && Lumine->GetMesh())
	{
		LeftHandTransform = EquippedWeapon->GetWeaponMesh()->GetSocketTransform(FName("hand_l_socket"), RTS_World);
		FVector OutPosition;
		FRotator OutRotation; 
		// Let the right hand be the reference in the bone space
		Lumine->GetMesh()->TransformToBoneSpace(FName("hand_r"), LeftHandTransform.GetLocation(), FRotator::ZeroRotator, OutPosition, OutRotation);
		LeftHandTransform.SetLocation(OutPosition);
		LeftHandTransform.SetRotation(FQuat(OutRotation));
	}
	
}
