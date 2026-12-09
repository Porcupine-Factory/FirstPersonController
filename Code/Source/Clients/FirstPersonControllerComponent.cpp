/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <Clients/FirstPersonControllerComponent.h>
#ifdef NETWORKFPC
#include <Multiplayer/NetworkFPC.h>
#include <Multiplayer/NetworkFPCBotAnimation.h>
#endif

#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Component/Entity.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Serialization/EditContext.h>

#include <AzFramework/Input/Devices/Gamepad/InputDeviceGamepad.h>
#include <AzFramework/Input/Devices/InputDeviceId.h>
#include <AzFramework/Physics/CollisionBus.h>
#include <AzFramework/Physics/Components/SimulatedBodyComponentBus.h>
#include <AzFramework/Physics/NameConstants.h>
#include <AzFramework/Physics/RigidBodyBus.h>
#include <AzFramework/Physics/SystemBus.h>

#include <Atom/RPI.Public/ViewportContext.h>
#include <Atom/RPI.Public/ViewportContextBus.h>

#include <PhysX/CharacterControllerBus.h>
#include <PhysX/Material/PhysXMaterial.h>
#include <System/PhysXSystem.h>

namespace FirstPersonController
{
    using namespace StartingPointInput;

    void FirstPersonControllerComponent::Reflect(AZ::ReflectContext* rc)
    {
        if (auto sc = azrtti_cast<AZ::SerializeContext*>(rc))
        {
            sc->Class<FirstPersonControllerComponent, AZ::Component>()
                // Input Bindings group
                ->Field("Forward Key", &FirstPersonControllerComponent::m_strForward)
                ->Field("Back Key", &FirstPersonControllerComponent::m_strBack)
                ->Field("Left Key", &FirstPersonControllerComponent::m_strLeft)
                ->Field("Right Key", &FirstPersonControllerComponent::m_strRight)
                ->Field("Camera Yaw Rotate Input", &FirstPersonControllerComponent::m_strYaw)
                ->Field("Camera Pitch Rotate Input", &FirstPersonControllerComponent::m_strPitch)
                ->Field("Sprint Key", &FirstPersonControllerComponent::m_strSprint)
                ->Field("Crouch Key", &FirstPersonControllerComponent::m_strCrouch)
                ->Field("Jump Key", &FirstPersonControllerComponent::m_strJump)

                // Camera group
                ->Field("Camera Interpolation", &FirstPersonControllerComponent::m_cameraInterpolation)
                ->Field("Camera Entity", &FirstPersonControllerComponent::m_cameraEntityId)
                ->Attribute(AZ::Edit::Attributes::ChangeNotify, &FirstPersonControllerComponent::SetCameraEntity)
                ->Field("Yaw Sensitivity", &FirstPersonControllerComponent::m_yawSensitivity)
                ->Field("Pitch Sensitivity", &FirstPersonControllerComponent::m_pitchSensitivity)
                ->Field("Camera Rotation Damp Factor", &FirstPersonControllerComponent::m_rotationDamp)

                // Direction Scale Factors group
                ->Field("Forward Scale", &FirstPersonControllerComponent::m_forwardScale)
                ->Field("Back Scale", &FirstPersonControllerComponent::m_backScale)
                ->Field("Left Scale", &FirstPersonControllerComponent::m_leftScale)
                ->Field("Right Scale", &FirstPersonControllerComponent::m_rightScale)

                // X&Y Movement group
                ->Field("Top Walking Speed", &FirstPersonControllerComponent::m_speed)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetSpeedUnit())
                ->Field("Walking Acceleration", &FirstPersonControllerComponent::m_accel)
                ->Attribute(
                    AZ::Edit::Attributes::Suffix,
                    AZStd::string::format(
                        " m%ss%s%s",
                        Physics::NameConstants::GetInterpunct().c_str(),
                        Physics::NameConstants::GetSuperscriptMinus().c_str(),
                        Physics::NameConstants::GetSuperscriptTwo().c_str()))
                ->Field("Deceleration Factor", &FirstPersonControllerComponent::m_decel)
                ->Field("Opposing Direction Deceleration Factor", &FirstPersonControllerComponent::m_opposingDecel)
                ->Field(
                    "Add Velocity For Physics Timestep Instead Of Tick", &FirstPersonControllerComponent::m_addVelocityForTimestepVsTick)
                ->Field("X&Y Movement Tracks Surface Inclines", &FirstPersonControllerComponent::m_velocityXCrossYTracksNormal)
                ->Field("Speed Reduced When Moving Up Inclines", &FirstPersonControllerComponent::m_movingUpInclineSlowed)
                ->Field("Instant Velocity Rotation", &FirstPersonControllerComponent::m_instantVelocityRotation)

                // Sprinting group
                ->Field("Sprint Forward Scale", &FirstPersonControllerComponent::m_sprintScaleForward)
                ->Field("Sprint Back Scale", &FirstPersonControllerComponent::m_sprintScaleBack)
                ->Field("Sprint Left Scale", &FirstPersonControllerComponent::m_sprintScaleLeft)
                ->Field("Sprint Right Scale", &FirstPersonControllerComponent::m_sprintScaleRight)
                ->Field("Sprint Acceleration Scale", &FirstPersonControllerComponent::m_sprintAccelScale)
                ->Field("Sprint Max Time", &FirstPersonControllerComponent::m_sprintMaxTime)
                ->Attribute(AZ::Edit::Attributes::Suffix, " s")
                ->Field("Sprint Cooldown Time", &FirstPersonControllerComponent::m_sprintTotalCooldownTime)
                ->Attribute(AZ::Edit::Attributes::Suffix, " s")
                ->Field("Sprint Backwards", &FirstPersonControllerComponent::m_sprintBackwards)
                ->Field("Sprint While Crouched", &FirstPersonControllerComponent::m_sprintWhileCrouched)
                ->Field("Sprint Enable Toggle", &FirstPersonControllerComponent::m_sprintEnableToggle)
                ->Field("Sprint Toggle Automatically", &FirstPersonControllerComponent::m_sprintToggleAutomatically)

                // Crouching group
                ->Field("Stand Collision Group", &FirstPersonControllerComponent::m_standCollisionGroupId)
                ->Field("Crouch Movement Speed Scale", &FirstPersonControllerComponent::m_crouchScale)
                ->Field("Crouch Acceleration Scale", &FirstPersonControllerComponent::m_crouchAccelScale)
                ->Field("Crouch Distance", &FirstPersonControllerComponent::m_crouchDistance)
                ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetLengthUnit())
                ->Field("Crouch Standing Head Clearance", &FirstPersonControllerComponent::m_uncrouchHeadSphereCastOffset)
                ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetLengthUnit())
                ->Field("Crouch Enable Toggle", &FirstPersonControllerComponent::m_crouchEnableToggle)
                ->Field("Crouch Jump Causes Standing", &FirstPersonControllerComponent::m_crouchJumpCausesStanding)
                ->Field("Crouch Sprint Causes Standing", &FirstPersonControllerComponent::m_crouchSprintCausesStanding)
                ->Field("Crouch Priority When Sprint Pressed", &FirstPersonControllerComponent::m_crouchPriorityWhenSprintPressed)
                ->Field("Crouch PID P Gain", &FirstPersonControllerComponent::m_crouchDownProportionalGain)
                ->Attribute(AZ::Edit::Attributes::Suffix, " N/m")
                ->Field("Crouch PID D Gain", &FirstPersonControllerComponent::m_crouchDownDerivativeGain)
                ->Attribute(AZ::Edit::Attributes::Suffix, AZStd::string::format(" N%ss/m", Physics::NameConstants::GetInterpunct().c_str()))
                ->Field("Crouch PID Derivative Filter Alpha", &FirstPersonControllerComponent::m_crouchDownDerivativeFilterAlpha)
                ->Field("Stand PID P Gain", &FirstPersonControllerComponent::m_standUpProportionalGain)
                ->Attribute(AZ::Edit::Attributes::Suffix, " N/m")
                ->Field("Stand PID D Gain", &FirstPersonControllerComponent::m_standUpDerivativeGain)
                ->Attribute(AZ::Edit::Attributes::Suffix, AZStd::string::format(" N%ss/m", Physics::NameConstants::GetInterpunct().c_str()))
                ->Field("Stand PID Derivative Filter Alpha", &FirstPersonControllerComponent::m_standUpDerivativeFilterAlpha)

                // Jumping group
                ->Field("Grounded Collision Group", &FirstPersonControllerComponent::m_groundedCollisionGroupId)
                ->Field("Jump Head Hit Collision Group", &FirstPersonControllerComponent::m_headCollisionGroupId)
                ->Field("Gravity", &FirstPersonControllerComponent::m_gravity)
                ->Attribute(
                    AZ::Edit::Attributes::Suffix,
                    AZStd::string::format(
                        " m%ss%s%s",
                        Physics::NameConstants::GetInterpunct().c_str(),
                        Physics::NameConstants::GetSuperscriptMinus().c_str(),
                        Physics::NameConstants::GetSuperscriptTwo().c_str()))
                ->Field("Jump Initial Velocity", &FirstPersonControllerComponent::m_jumpInitialVelocity)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetSpeedUnit())
                ->Field("Second Jump Initial Velocity", &FirstPersonControllerComponent::m_jumpSecondInitialVelocity)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetSpeedUnit())
                ->Field("Jump Held Gravity Factor", &FirstPersonControllerComponent::m_jumpHeldGravityFactor)
                ->Field("Jump Falling Gravity Factor", &FirstPersonControllerComponent::m_jumpFallingGravityFactor)
                ->Field("X&Y Acceleration Jump Factor", &FirstPersonControllerComponent::m_jumpAccelFactor)
                ->Field(
                    "Ground Sphere Casts' Radius Percentage Increase",
                    &FirstPersonControllerComponent::m_groundSphereCastsRadiusPercentageIncrease)
                ->Attribute(AZ::Edit::Attributes::Suffix, " %")
                ->Field("Grounded Offset", &FirstPersonControllerComponent::m_groundedSphereCastOffset)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetLengthUnit())
                ->Field("Ground Close Offset", &FirstPersonControllerComponent::m_groundCloseSphereCastOffset)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetLengthUnit())
                ->Field("Jump Hold Distance", &FirstPersonControllerComponent::m_jumpHoldDistance)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetLengthUnit())
                ->Field("Jump Head Hit Detection Distance", &FirstPersonControllerComponent::m_jumpHeadSphereCastOffset)
                ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetLengthUnit())
                ->Field("Jump Head Hit Sets Apogee", &FirstPersonControllerComponent::m_headHitSetsApogee)
                ->Field("Jump Head Hit Ignore Dynamic Rigid Bodies", &FirstPersonControllerComponent::m_jumpHeadIgnoreDynamicRigidBodies)
                ->Field("Jump While Crouched", &FirstPersonControllerComponent::m_jumpWhileCrouched)
                ->Field("Enable Double Jump", &FirstPersonControllerComponent::m_doubleJumpEnabled)
                ->Field("Coyote Time", &FirstPersonControllerComponent::m_coyoteTime)
                ->Attribute(AZ::Edit::Attributes::Suffix, " s")
                ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                ->Field("Apply Gravity During Coyote Time", &FirstPersonControllerComponent::m_applyGravityDuringCoyoteTime)
                ->Field("Last Ground Normal Applies During Coyote Time", &FirstPersonControllerComponent::m_coyoteTimeTracksLastNormal)
                ->Field("Update X&Y Velocity When Ascending", &FirstPersonControllerComponent::m_updateXYAscending)
                ->Field("Update X&Y Velocity When Descending", &FirstPersonControllerComponent::m_updateXYDescending)
                ->Field("Update X&Y Velocity Only When Ground Close", &FirstPersonControllerComponent::m_updateXYOnlyNearGround)

                // Impulse group
                ->Field("Impulse", &FirstPersonControllerComponent::m_enableImpulses)
                ->Field("Use Friction For Deceleration", &FirstPersonControllerComponent::m_impulseDecelUsesFriction)
                ->Field("Mass", &FirstPersonControllerComponent::m_characterMass)
                ->Attribute(AZ::Edit::Attributes::Min, 0.00001f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " " + Physics::NameConstants::GetMassUnit())
                ->Field("Impulse Linear Damping", &FirstPersonControllerComponent::m_impulseLinearDamp)
                ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                ->Field("Impulse Constant Deceleration", &FirstPersonControllerComponent::m_impulseConstantDecel)
                ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                ->Attribute(
                    AZ::Edit::Attributes::Suffix,
                    AZStd::string::format(
                        " m%ss%s%s",
                        Physics::NameConstants::GetInterpunct().c_str(),
                        Physics::NameConstants::GetSuperscriptMinus().c_str(),
                        Physics::NameConstants::GetSuperscriptTwo().c_str()))

                // Hit Detection group
                ->Field("Hit Detection", &FirstPersonControllerComponent::m_enableCharacterHits)
                ->Field("Capsule Radius Detection Percentage Increase", &FirstPersonControllerComponent::m_hitRadiusPercentageIncrease)
                ->Attribute(AZ::Edit::Attributes::Min, -100.f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " %")
                ->Field(
                    "Capsule Radius Detection Percentage IncreaseWhileIdle",
                    &FirstPersonControllerComponent::m_hitRadiusPercentageIncreaseWhileIdle)
                ->Attribute(AZ::Edit::Attributes::Min, -100.f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " %")
                ->Field("Capsule Height Detection Percentage Increase", &FirstPersonControllerComponent::m_hitHeightPercentageIncrease)
                ->Attribute(AZ::Edit::Attributes::Min, -100.f)
                ->Attribute(AZ::Edit::Attributes::Suffix, " %")
                ->Field("Hit Detection Group", &FirstPersonControllerComponent::m_characterHitCollisionGroupId)
                ->Version(1);

            if (AZ::EditContext* ec = sc->GetEditContext())
            {
                using namespace AZ::Edit::Attributes;
                ec->Class<FirstPersonControllerComponent>(
                      "First Person Controller",
                      "The First Person Controller component gives you a fully-featured character controller for your first person game")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AppearsInAddComponentMenu, AZ_CRC_CE("Game"))
                    ->Attribute(Category, "First Person Controller")
                    ->Attribute(AZ::Edit::Attributes::HelpPageURL, "https://www.youtube.com/watch?v=O7rtXNlCNQQ")

                    ->ClassElement(AZ::Edit::ClassElements::Group, "Input Bindings")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strForward,
                        "Forward Key",
                        "Key for moving forward. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strBack,
                        "Back Key",
                        "Key for moving backward. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strLeft,
                        "Left Key",
                        "Key for moving left. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strRight,
                        "Right Key",
                        "Key for moving right. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strYaw,
                        "Camera Yaw Rotate Input",
                        "Camera (and Character) left/right rotation control. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strPitch,
                        "Camera Pitch Rotate Input",
                        "Camera up/down rotation control. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strSprint,
                        "Sprint Key",
                        "Key for sprinting. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strCrouch,
                        "Crouch Key",
                        "Key for crouching. Must match an Event Name in the .inputbindings file.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_strJump,
                        "Jump Key",
                        "Key for jumping. Must match an Event Name in the .inputbindings file.")

                    ->ClassElement(AZ::Edit::ClassElements::Group, "Camera")
                    ->Attribute(AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_cameraInterpolation,
                        "Camera Interpolation",
                        "If enabled, the camera follows the character using linear interpolation on the frame tick; otherwise, the camera "
                        "follows its parent transform.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_cameraEntityId,
                        "Camera Entity",
                        "The camera entity to use for the first-person view.")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_yawSensitivity,
                        "Yaw Sensitivity",
                        "Camera left/right rotation sensitivity. Making this negative will invert the yaw rotation.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_pitchSensitivity,
                        "Pitch Sensitivity",
                        "Camera up/down rotation sensitivity. Making this negative will invert the pitch rotation.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_rotationDamp,
                        "Camera Rotation Damp Factor",
                        "The 'smoothness' of the camera rotation. Applies a damp factor to the camera rotation. Setting this to anything "
                        "greater than or equal to 100 will disable this effect.")

                    ->ClassElement(AZ::Edit::ClassElements::Group, "X&Y Movement")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_speed,
                        "Top Walking Speed",
                        "Determines maximum walking speed of the character.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_accel,
                        "Walking Acceleration",
                        "Determines how quickly the character will reach the desired velocity.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_decel,
                        "Deceleration Factor",
                        "Determines how quickly the character will stop. The product of this number and Walking Acceleration determines "
                        "the resulting deceleration. It is suggested to use a number greater than or equal to 1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_opposingDecel,
                        "Opposing Direction Deceleration Factor",
                        "Determines the deceleration when opposing the current direction of motion. The product of this number and Walking "
                        "Acceleration creates the deceleration that's used. It is suggested to use a number greater than or equal to "
                        "1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_addVelocityForTimestepVsTick,
                        "Add Velocity For Physics Timestep Instead Of Tick",
                        "If this is enabled then the velocity will be applied on each physics timestep, if it is disabled then the "
                        "velocity will be applied on each tick (frame). If NetworkFPC is present then this will be set to true.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_velocityXCrossYTracksNormal,
                        "X&Y Movement Tracks Surface Inclines",
                        "Determines whether the character's X&Y movement will be tilted in order to follow inclines. This will apply up to "
                        "the max angle that is specified in the PhysX Character Controller component.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_movingUpInclineSlowed,
                        "Speed Reduced When Moving Up Inclines",
                        "Determines whether the character's X&Y movement speed is reduced when going up inclines.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetVelocityXCrossYTracksNormal)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_instantVelocityRotation,
                        "Instant Velocity Rotation",
                        "Determines whether the velocity vector can rotate instantaneously with respect to the world coordinate system, if "
                        "set to false then the acceleration and deceleration will apply when rotating the character.")

                    ->ClassElement(AZ::Edit::ClassElements::Group, "Direction Scale Factors")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr, &FirstPersonControllerComponent::m_forwardScale, "Forward Scale", "Forward movement scale factor.")
                    ->DataElement(nullptr, &FirstPersonControllerComponent::m_backScale, "Back Scale", "Back movement scale factor.")
                    ->DataElement(nullptr, &FirstPersonControllerComponent::m_leftScale, "Left Scale", "Left movement scale factor.")
                    ->DataElement(nullptr, &FirstPersonControllerComponent::m_rightScale, "Right Scale", "Right movement scale factor.")

                    ->ClassElement(AZ::Edit::ClassElements::Group, "Sprinting")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintScaleForward,
                        "Sprint Forward Scale",
                        "Determines the sprint factor applied in the forward direction. It is suggested to use a number greater than or "
                        "equal to 1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintScaleBack,
                        "Sprint Back Scale",
                        "Determines the sprint factor applied in the back direction. It is suggested to use a number greater than or equal "
                        "to 1.0 for this. When set to 1.0, it makes it so that there will be no sprint applied when moving only backwards "
                        "(not considering left/right component to the movement).")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintScaleLeft,
                        "Sprint Left Scale",
                        "Determines the sprint factor applied in the left direction. It is suggested to use a number greater than or equal "
                        "to 1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintScaleRight,
                        "Sprint Right Scale",
                        "Determines the sprint factor applied in the right direction. It is suggested to use a number greater than or "
                        "equal to 1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintAccelScale,
                        "Sprint Acceleration Scale",
                        "Determines how quickly the character will reach the desired velocity while sprinting. It is suggested to use a "
                        "number greater than or equal to 1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintMaxTime,
                        "Sprint Max Time",
                        "The maximum consecutive sprinting time before beginning Sprint Cooldown. The underlying quantity of Stamina is "
                        "set by this number.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintTotalCooldownTime,
                        "Sprint Cooldown Time",
                        "The time required to wait before sprinting or using Stamina once Sprint Max Time has been reached or "
                        "Stamina hits 0%.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintBackwards,
                        "Sprint Backwards",
                        "Determines whether sprint can be applied when there is any backwards component to the movement. Enabling this "
                        "does not inherently make it so you can sprint backwards. You will also have to set Sprint Back Scale to something "
                        "greater than 1.0 to have that effect. If Sprint Back, Left, and Right Scale are all set to 1.0, then this "
                        "effectively does nothing.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintWhileCrouched,
                        "Sprint While Crouched",
                        "Determines whether the character can sprint while crouched.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintEnableToggle,
                        "Sprint Enable Toggle",
                        "Determines whether the sprint key toggles sprinting. Disabling this requires the sprint key to be held to "
                        "keep sprinting.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_sprintToggleAutomatically,
                        "Sprint Toggle Automatically",
                        "Determines whether sprint is engaged automatically when stopping and moving again or when stamina replenishes.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetSprintEnableToggle)

                    ->ClassElement(AZ::Edit::ClassElements::Group, "Crouching")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_standCollisionGroupId,
                        "Stand Collision Group",
                        "Collision group that can prevent the character from standing up when the character's head hits "
                        "something in this group.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchScale,
                        "Crouch Movement Speed Scale",
                        "Determines how much slower the character will move when crouched. The product of this number and the top walk "
                        "speed is the top crouch walk speed.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchAccelScale,
                        "Crouch Acceleration Scale",
                        "Determines how quickly the character will reach the desired velocity when crouching down and when fully crouched. "
                        "It is suggested to use a number less than or equal to 1.0 for this.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchDistance,
                        "Crouch Distance",
                        "Determines the distance the camera will move on the Z axis and the reduction in the PhysX Character Controller's "
                        "capsule collider height. This number cannot be greater than the capsule's height minus two times its radius.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_uncrouchHeadSphereCastOffset,
                        "Crouch Standing Head Clearance",
                        "Determines the distance above the player's head to detect whether there is an obstruction and prevent them from "
                        "fully standing up if there is.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchEnableToggle,
                        "Crouch Enable Toggle",
                        "Determines whether the crouch key toggles crouching. Disabling this requires the crouch key to be held to "
                        "maintain crouch.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchJumpCausesStanding,
                        "Crouch Jump Causes Standing",
                        "Determines whether pressing jump while crouched causes the character to stand up, and then jump once fully "
                        "standing if the jump key is held. Disabling this will prevent jumping while crouched.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchSprintCausesStanding,
                        "Crouch Sprint Causes Standing",
                        "Determines whether pressing sprint while crouched causes the character to stand up, "
                        "and then sprint once fully standing.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchPriorityWhenSprintPressed,
                        "Crouch Priority When Sprint Pressed",
                        "Determines whether pressing crouch while sprint is held causes the character to crouch.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchDownProportionalGain,
                        "Crouch PID P Gain",
                        "Proportional gain for crouch down PID (higher = faster response, more overshoot/oscillations).")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchDownDerivativeGain,
                        "Crouch PID D Gain",
                        "Derivative gain for crouch down PID (higher = more damping, reduces oscillations but may slow response).")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_crouchDownDerivativeFilterAlpha,
                        "Crouch PID Derivative Filter Alpha",
                        "Low-pass filter strength for derivative term (0-1; higher = smoother derivative, less noise).")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_standUpProportionalGain,
                        "Stand PID P Gain",
                        "Proportional gain for stand up PID (higher = faster response, more overshoot/oscillations).")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_standUpDerivativeGain,
                        "Stand PID D Gain",
                        "Derivative gain for stand up PID (higher = more damping, reduces oscillations but may slow response).")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_standUpDerivativeFilterAlpha,
                        "Stand PID Derivative Filter Alpha",
                        "Low-pass filter strength for derivative term (0-1; higher = smoother derivative, less noise).")

                    ->ClassElement(AZ::Edit::ClassElements::Group, "Jumping")
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_groundedCollisionGroupId,
                        "Grounded Collision Group",
                        "The collision group which will be used for the ground detection.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_headCollisionGroupId,
                        "Jump Head Hit Collision Group",
                        "The collision group which will be used for the jump head hit detection.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpWhileCrouched,
                        "Jump While Crouched",
                        "Allow jumping while crouched.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_gravity,
                        "Gravity",
                        "Z Acceleration due to gravity, set this to zero if using the PhysX Character Gameplay "
                        "component's gravity instead.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpInitialVelocity,
                        "Jump Initial Velocity",
                        "The velocity used when initiating the jump.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpSecondInitialVelocity,
                        "Second Jump Initial Velocity",
                        "The initial velocity that's used for the second jump.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetDoubleJump)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpHeldGravityFactor,
                        "Jump Held Gravity Factor",
                        "The factor applied to the character's gravity for the beginning of the jump.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpFallingGravityFactor,
                        "Jump Falling Gravity Factor",
                        "The factor applied to the character's gravity when the character is falling. This applies during any ungrounded "
                        "descent, whereas during a jump ascent, the Gravity value is used along with the Jump Held Gravity Factor.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpAccelFactor,
                        "X&Y Acceleration Jump Factor",
                        "X&Y acceleration factor while in the air. This depends on whether Update X&Y Velocity When Ascending, Update X&Y "
                        "Velocity When Descending, or Update X&Y Velocity Only When Ground Close is enabled.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpHoldDistance,
                        "Jump Hold Distance",
                        "Effectively determines the time that jump may be held. During this initial period of the jump, the Jump Held "
                        "Gravity Factor is applied, making the maximum height greater. If the number entered here exceeds the calculated "
                        "apogee, you will get a warning message.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_groundedSphereCastOffset,
                        "Grounded Offset",
                        "Determines the offset distance between the bottom of the character and ground. It is highly recommended to set "
                        "the PhysX Character Controller component's Scale value to 1.0, or very close to it, in order to ensure that the "
                        "spherecasts successfully hit other PhysX Character entities.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_groundCloseSphereCastOffset,
                        "Ground Close Offset",
                        "Determines the offset distance between the bottom of the character and ground.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_groundSphereCastsRadiusPercentageIncrease,
                        "Ground Sphere Casts' Radius Percentage Increase",
                        "The percentage increase in the radius of the ground and ground close sphere casts over the PhysX Character "
                        "Controller's capsule radius.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpHeadSphereCastOffset,
                        "Jump Head Hit Detection Distance",
                        "The distance above the character's head where an obstruction will be detected for jumping. The apogee of the jump "
                        "occurs when there is a collision.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_headHitSetsApogee,
                        "Jump Head Hit Sets Apogee",
                        "Determines whether a collision with the head hit sphere cast causes the character's jump velocity to imminently "
                        "stop, defining that point as the apogee of a jump.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_jumpHeadIgnoreDynamicRigidBodies,
                        "Jump Head Hit Ignore Dynamic Rigid Bodies",
                        "Determines whether or not non-kinematic (dynamic) rigid bodies are ignored by the "
                        "jump head collision detection system.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_doubleJumpEnabled,
                        "Enable Double Jump",
                        "Turn this on to enable double jumping.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_coyoteTime,
                        "Coyote Time",
                        "Grace period after walking off a ledge during which a jump is still allowed.")
                    ->Attribute(AZ::Edit::Attributes::Min, 0.f)
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_applyGravityDuringCoyoteTime,
                        "Apply Gravity During Coyote Time",
                        "If disabled, gravity is not applied during the coyote time, allowing the character to 'hang' briefly when "
                        "walking off a ledge.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetCoyoteTimeGreaterThanZero)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_coyoteTimeTracksLastNormal,
                        "Last Ground Normal Applies During Coyote Time",
                        "Determines if the last normal vector that the character was in contact with when walking off a ledge is kept "
                        "applied during coyote time.")
                    ->Attribute(
                        AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetCoyoteTimeGreaterThanZeroAndNoGravityDuring)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_updateXYAscending,
                        "Update X&Y Velocity When Ascending",
                        "Allows movement in X&Y during a jump’s ascent.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_updateXYDescending,
                        "Update X&Y Velocity When Descending",
                        "Allows movement in X&Y during a jump’s descent.")
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_updateXYOnlyNearGround,
                        "Update X&Y Velocity Only When Ground Close",
                        "Allows movement in X&Y only if close to an acceptable ground entity. According to the distance set in Jump Hold "
                        "Distance. If the ascending and descending options are disabled, then this will effectively do nothing.")

                    ->GroupElementToggle("Impulse", &FirstPersonControllerComponent::m_enableImpulses)
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_impulseDecelUsesFriction,
                        "Use Friction For Deceleration",
                        "Use the PhysX collider's coefficient of friction beneath the character to determine the constant deceleration the "
                        "character will experience when an impulse is applied. This calculation will be used instead of value entered in "
                        "'Impulse Constant Deceleration', but can still be used along with 'Impulse Linear Damping' if it is non-zero.")
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableImpulses)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_characterMass,
                        "Mass",
                        "Mass of the character for impulse calculations.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableImpulses)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_impulseLinearDamp,
                        "Impulse Linear Damping",
                        "Slows down the character after an impulse the same way as is done by the PhysX Dynamic Rigid Body component, "
                        "using a first-order homogeneous linear recurrence relation. Specifically, the velocity decays by a factor of (1 - "
                        "Linear Damping / Fixed Time Step). Linear damping behaves like to Stokes' Law whereas constant deceleration "
                        "behaves the same as kinetic friction. This is used in combination with Impulse Constant Deceleration, set either "
                        "to zero to use just one or the other.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableImpulses)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_impulseConstantDecel,
                        "Impulse Constant Deceleration",
                        "The constant rate at which the component of the character's velocity that's due to impulses is reduced over time. "
                        "A constant deceleration behaves the same as kinetic friction whereas linear damping behaves like Stokes' Law. "
                        "This is used in combination with Impulse Linear Damping, set either to zero to use just one or the other. If 'Use "
                        "Friction For Deceleration' is turned on then this constant will not be used.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableImpulsesAndNotDecelUsesFriction)

                    ->GroupElementToggle("Hit Detection", &FirstPersonControllerComponent::m_enableCharacterHits)
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->Attribute(AZ::Edit::Attributes::ChangeNotify, AZ::Edit::PropertyRefreshLevels::AttributesAndValues)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_hitRadiusPercentageIncrease,
                        "Capsule Radius Detection Percentage Increase",
                        "Percentage to increase the character's capsule collider radius by to determine hits / collisions. It is highly "
                        "recommended to set the PhysX Character Controller component's Scale value to 1.0, or very close to it, in order "
                        "to ensure that the spherecasts successfully hit other PhysX Character entities.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableCharacterHits)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_hitRadiusPercentageIncreaseWhileIdle,
                        "Capsule Radius Detection Percentage Increase While Idle",
                        "Percentage to increase the character's capsule collider radius by to determine hits / collisions "
                        "while the character isn't moving.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableCharacterHits)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_hitHeightPercentageIncrease,
                        "Capsule Height Detection Percentage Increase",
                        "Percentage to increase the character's capsule collider height by to determine hits / collisions.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableCharacterHits)
                    ->DataElement(
                        nullptr,
                        &FirstPersonControllerComponent::m_characterHitCollisionGroupId,
                        "Hit Detection Group",
                        "Collision group that will be detected by the capsule shapecast.")
                    ->Attribute(AZ::Edit::Attributes::Visibility, &FirstPersonControllerComponent::GetEnableCharacterHits);
            }
        }

        if (auto bc = azrtti_cast<AZ::BehaviorContext*>(rc))
        {
            bc->EBus<FirstPersonControllerComponentNotificationBus>("FirstPersonControllerComponentNotificationBus")
                ->Handler<FirstPersonControllerComponentNotificationHandler>();

            bc->EBus<FirstPersonControllerComponentRequestBus>("FirstPersonControllerComponentRequestBus")
                ->Attribute(AZ::Script::Attributes::Scope, AZ::Script::Attributes::ScopeFlags::Common)
                ->Attribute(AZ::Script::Attributes::Module, "controller")
                ->Attribute(AZ::Script::Attributes::Category, "First Person Controller")
                ->Event("Get Character EntityId", &FirstPersonControllerComponentRequests::GetCharacterEntityId)
                ->Event("Get Active Camera EntityId", &FirstPersonControllerComponentRequests::GetActiveCameraEntityId)
                ->Event("Get Active Camera Entity Pointer", &FirstPersonControllerComponentRequests::GetActiveCameraEntityPtr)
                ->Event("Set Camera Entity", &FirstPersonControllerComponentRequests::SetCameraEntity)
                ->Event("Get Make Camera Child Of Character", &FirstPersonControllerComponentRequests::GetMakeCameraChildOfCharacter)
                ->Event("Set Make Camera Child Of Character", &FirstPersonControllerComponentRequests::SetMakeCameraChildOfCharacter)
                ->Event("Get Is Camera Child Of Character", &FirstPersonControllerComponentRequests::IsCameraChildOfCharacter)
                ->Event("Get Camera Interpolation", &FirstPersonControllerComponentRequests::GetCameraInterpolation)
                ->Event("Set Camera Interpolation", &FirstPersonControllerComponentRequests::SetCameraInterpolation)
                ->Event("Get Camera Interpolation X Y Offset", &FirstPersonControllerComponentRequests::GetCameraInterpolationXYOffset)
                ->Event("Set Camera Interpolation X Y Offset", &FirstPersonControllerComponentRequests::SetCameraInterpolationXYOffset)
                ->Event(
                    "Get NetworkFPC Keep Camera At Character", &FirstPersonControllerComponentRequests::GetNetworkFPCKeepCameraAtCharacter)
                ->Event(
                    "Set NetworkFPC Keep Camera At Character", &FirstPersonControllerComponentRequests::SetNetworkFPCKeepCameraAtCharacter)
                ->Event("Get Eye Height", &FirstPersonControllerComponentRequests::GetEyeHeight)
                ->Event("Set Eye Height", &FirstPersonControllerComponentRequests::SetEyeHeight)
                ->Event("Get Camera Local Z Travel Distance", &FirstPersonControllerComponentRequests::GetCameraLocalZTravelDistance)
                ->Event("Get Camera Rotation Transform", &FirstPersonControllerComponentRequests::GetCameraRotationTransform)
                ->Event("Get Child EntityIds", &FirstPersonControllerComponentRequests::GetChildEntityIds)
                ->Event("Reacquire Capsule Dimensions", &FirstPersonControllerComponentRequests::ReacquireCapsuleDimensions)
                ->Event("Reacquire Max Slope Angle", &FirstPersonControllerComponentRequests::ReacquireMaxSlopeAngle)
                ->Event("Get Forward Event Name", &FirstPersonControllerComponentRequests::GetForwardEventName)
                ->Event("Set Forward Event Name", &FirstPersonControllerComponentRequests::SetForwardEventName)
                ->Event("Get Forward Scale", &FirstPersonControllerComponentRequests::GetForwardScale)
                ->Event("Set Forward Scale", &FirstPersonControllerComponentRequests::SetForwardScale)
                ->Event("Get Forward Input Value", &FirstPersonControllerComponentRequests::GetForwardInputValue)
                ->Event("Set Forward Input Value", &FirstPersonControllerComponentRequests::SetForwardInputValue)
                ->Event("Get Back Event Name", &FirstPersonControllerComponentRequests::GetBackEventName)
                ->Event("Set Back Event Name", &FirstPersonControllerComponentRequests::SetBackEventName)
                ->Event("Get Back Scale", &FirstPersonControllerComponentRequests::GetBackScale)
                ->Event("Set Back Scale", &FirstPersonControllerComponentRequests::SetBackScale)
                ->Event("Get Back Input Value", &FirstPersonControllerComponentRequests::GetBackInputValue)
                ->Event("Set Back Input Value", &FirstPersonControllerComponentRequests::SetBackInputValue)
                ->Event("Get Left Event Name", &FirstPersonControllerComponentRequests::GetLeftEventName)
                ->Event("Set Left Event Name", &FirstPersonControllerComponentRequests::SetLeftEventName)
                ->Event("Get Left Scale", &FirstPersonControllerComponentRequests::GetLeftScale)
                ->Event("Set Left Scale", &FirstPersonControllerComponentRequests::SetLeftScale)
                ->Event("Get Left Input Value", &FirstPersonControllerComponentRequests::GetLeftInputValue)
                ->Event("Set Left Input Value", &FirstPersonControllerComponentRequests::SetLeftInputValue)
                ->Event("Get Right Event Name", &FirstPersonControllerComponentRequests::GetRightEventName)
                ->Event("Set Right Event Name", &FirstPersonControllerComponentRequests::SetRightEventName)
                ->Event("Get Right Scale", &FirstPersonControllerComponentRequests::GetRightScale)
                ->Event("Set Right Scale", &FirstPersonControllerComponentRequests::SetRightScale)
                ->Event("Get Right Input Value", &FirstPersonControllerComponentRequests::GetRightInputValue)
                ->Event("Set Right Input Value", &FirstPersonControllerComponentRequests::SetRightInputValue)
                ->Event("Get Yaw Event Name", &FirstPersonControllerComponentRequests::GetYawEventName)
                ->Event("Set Yaw Event Name", &FirstPersonControllerComponentRequests::SetYawEventName)
                ->Event("Get Yaw Input Value", &FirstPersonControllerComponentRequests::GetYawInputValue)
                ->Event("Set Yaw Input Value", &FirstPersonControllerComponentRequests::SetYawInputValue)
                ->Event("Get Pitch Event Name", &FirstPersonControllerComponentRequests::GetPitchEventName)
                ->Event("Set Pitch Event Name", &FirstPersonControllerComponentRequests::SetPitchEventName)
                ->Event("Get Pitch Input Value", &FirstPersonControllerComponentRequests::GetPitchInputValue)
                ->Event("Set Pitch Input Value", &FirstPersonControllerComponentRequests::SetPitchInputValue)
                ->Event("Get Sprint Event Name", &FirstPersonControllerComponentRequests::GetSprintEventName)
                ->Event("Set Sprint Event Name", &FirstPersonControllerComponentRequests::SetSprintEventName)
                ->Event("Get Sprint Input Value", &FirstPersonControllerComponentRequests::GetSprintInputValue)
                ->Event("Set Sprint Input Value", &FirstPersonControllerComponentRequests::SetSprintInputValue)
                ->Event("Get Sprint Effective Value", &FirstPersonControllerComponentRequests::GetSprintEffectiveValue)
                ->Event("Set Sprint Effective Value", &FirstPersonControllerComponentRequests::SetSprintEffectiveValue)
                ->Event("Get Sprint Input Engaged", &FirstPersonControllerComponentRequests::GetSprintInputEngaged)
                ->Event("Set Sprint Input Engaged", &FirstPersonControllerComponentRequests::SetSprintInputEngaged)
                ->Event("Get Crouch Event Name", &FirstPersonControllerComponentRequests::GetCrouchEventName)
                ->Event("Set Crouch Event Name", &FirstPersonControllerComponentRequests::SetCrouchEventName)
                ->Event("Get Crouch Input Value", &FirstPersonControllerComponentRequests::GetCrouchInputValue)
                ->Event("Set Crouch Input Value", &FirstPersonControllerComponentRequests::SetCrouchInputValue)
                ->Event("Get Jump Event Name", &FirstPersonControllerComponentRequests::GetJumpEventName)
                ->Event("Set Jump Event Name", &FirstPersonControllerComponentRequests::SetJumpEventName)
                ->Event("Get Jump Input Value", &FirstPersonControllerComponentRequests::GetJumpInputValue)
                ->Event("Set Jump Input Value", &FirstPersonControllerComponentRequests::SetJumpInputValue)
                ->Event("Get Forward Back Cancel Out", &FirstPersonControllerComponentRequests::GetForwardBackCancelOut)
                ->Event("Set Forward Back Cancel Out", &FirstPersonControllerComponentRequests::SetForwardBackCancelOut)
                ->Event("Get Grounded", &FirstPersonControllerComponentRequests::GetGrounded)
                ->Event("Get Fell Distance", &FirstPersonControllerComponentRequests::GetFellDistance)
                ->Event("Get Soon Fell Distance", &FirstPersonControllerComponentRequests::GetSoonFellDistance)
                ->Event("Set Grounded For Tick", &FirstPersonControllerComponentRequests::SetGroundedForTick)
                ->Event("Get Number of Ticks Buffer Grounded", &FirstPersonControllerComponentRequests::GetNumTicksRecentGrounded)
                ->Event("Set Number of Ticks Buffer Grounded", &FirstPersonControllerComponentRequests::SetNumTicksRecentGrounded)
                ->Event("Get Script Jump", &FirstPersonControllerComponentRequests::GetScriptJump)
                ->Event("Set Script Jump", &FirstPersonControllerComponentRequests::SetScriptJump)
                ->Event("Get Ground Hit EntityIds", &FirstPersonControllerComponentRequests::GetGroundHitEntityIds)
                ->Event("Get Ground Scene Query Hits", &FirstPersonControllerComponentRequests::GetGroundSceneQueryHits)
                ->Event("Get Ground Close Scene Query Hits", &FirstPersonControllerComponentRequests::GetGroundCloseSceneQueryHits)
                ->Event(
                    "Get Ground Close Coyote Time Scene Query Hits",
                    &FirstPersonControllerComponentRequests::GetGroundCloseCoyoteTimeSceneQueryHits)
                ->Event("Get Ground Sum Normals Direction", &FirstPersonControllerComponentRequests::GetGroundSumNormalsDirection)
                ->Event(
                    "Get Ground Close Sum Normals Direction", &FirstPersonControllerComponentRequests::GetGroundCloseSumNormalsDirection)
                ->Event("Get Character Hits In Group Name", &FirstPersonControllerComponentRequests::GetCharacterHitsInGroupName)
                ->Event(
                    "Get EntityIds Character Hit In Group Name",
                    &FirstPersonControllerComponentRequests::GetEntityIdsCharacterHitInGroupName)
                ->Event("Get Ground Close", &FirstPersonControllerComponentRequests::GetGroundClose)
                ->Event("Set Ground Close For Tick", &FirstPersonControllerComponentRequests::SetGroundCloseForTick)
                ->Event("Get Grounded Collision Group Name", &FirstPersonControllerComponentRequests::GetGroundedCollisionGroupName)
                ->Event("Set Grounded Collision Group Name", &FirstPersonControllerComponentRequests::SetGroundedCollisionGroup)
                ->Event("Get Air Time", &FirstPersonControllerComponentRequests::GetAirTime)
                ->Event("Get Gravity", &FirstPersonControllerComponentRequests::GetGravity)
                ->Event("Set Gravity", &FirstPersonControllerComponentRequests::SetGravity)
                ->Event("Get Target Velocity Using World", &FirstPersonControllerComponentRequests::GetTargetVelocityWorld)
                ->Event("Get Target Velocity Using Character Heading", &FirstPersonControllerComponentRequests::GetTargetVelocityHeading)
                ->Event("Get Next Likely Translation", &FirstPersonControllerComponentRequests::GetNextLikelyTranslation)
                ->Event("Get Next Next Likely Translation", &FirstPersonControllerComponentRequests::GetNextNextLikelyTranslation)
                ->Event(
                    "Get Next Likely Target Velocity Using World",
                    &FirstPersonControllerComponentRequests::GetNextLikelyTargetVelocityWorld)
                ->Event(
                    "Get Next Likely Target Velocity Using Character Heading",
                    &FirstPersonControllerComponentRequests::GetNextLikelyTargetVelocityHeading)
                ->Event("Get Velocity Close Tolerance", &FirstPersonControllerComponentRequests::GetVelocityCloseTolerance)
                ->Event("Set Velocity Close Tolerance", &FirstPersonControllerComponentRequests::SetVelocityCloseTolerance)
                ->Event("Get Velocity XcrossY Direction", &FirstPersonControllerComponentRequests::GetVelocityXCrossYDirection)
                ->Event("Set Velocity XcrossY Direction", &FirstPersonControllerComponentRequests::SetVelocityXCrossYDirection)
                ->Event("Get Velocity XcrossY Tracks Normal", &FirstPersonControllerComponentRequests::GetVelocityXCrossYTracksNormal)
                ->Event("Set Velocity XcrossY Tracks Normal", &FirstPersonControllerComponentRequests::SetVelocityXCrossYTracksNormal)
                ->Event(
                    "Get Speed Reduced When Moving Up Inclines",
                    &FirstPersonControllerComponentRequests::GetSpeedReducedWhenMovingUpInclines)
                ->Event(
                    "Set Speed Reduced When Moving Up Inclines",
                    &FirstPersonControllerComponentRequests::SetSpeedReducedWhenMovingUpInclines)
                ->Event("Get Velocity Z Positive Direction", &FirstPersonControllerComponentRequests::GetVelocityZPosDirection)
                ->Event("Set Velocity Z Positive Direction", &FirstPersonControllerComponentRequests::SetVelocityZPosDirection)
                ->Event("Get Sphere Casts Axis Direction", &FirstPersonControllerComponentRequests::GetSphereCastsAxisDirectionPose)
                ->Event("Set Sphere Casts Axis Direction", &FirstPersonControllerComponentRequests::SetSphereCastsAxisDirectionPose)
                ->Event("Get Jump Held Gravity Factor", &FirstPersonControllerComponentRequests::GetJumpHeldGravityFactor)
                ->Event("Set Jump Held Gravity Factor", &FirstPersonControllerComponentRequests::SetJumpHeldGravityFactor)
                ->Event("Get Jump Falling Gravity Factor", &FirstPersonControllerComponentRequests::GetJumpFallingGravityFactor)
                ->Event("Set Jump Falling Gravity Factor", &FirstPersonControllerComponentRequests::SetJumpFallingGravityFactor)
                ->Event("Get Acceleration XY Jump Factor", &FirstPersonControllerComponentRequests::GetJumpAccelFactor)
                ->Event("Set Acceleration XY Jump Factor", &FirstPersonControllerComponentRequests::SetJumpAccelFactor)
                ->Event("Get Update Velocity XY When Ascending", &FirstPersonControllerComponentRequests::GetUpdateXYAscending)
                ->Event("Set Update Velocity XY When Ascending", &FirstPersonControllerComponentRequests::SetUpdateXYAscending)
                ->Event("Get Update Velocity XY When Descending", &FirstPersonControllerComponentRequests::GetUpdateXYDescending)
                ->Event("Set Update Velocity XY When Descending", &FirstPersonControllerComponentRequests::SetUpdateXYDescending)
                ->Event("Get Update Velocity XY Only Near Ground", &FirstPersonControllerComponentRequests::GetUpdateXYOnlyNearGround)
                ->Event("Set Update Velocity XY Only Near Ground", &FirstPersonControllerComponentRequests::SetUpdateXYOnlyNearGround)
                ->Event(
                    "Get Add Velocity For Physics Timestep Vs Tick",
                    &FirstPersonControllerComponentRequests::GetAddVelocityForTimestepVsTick)
                ->Event(
                    "Set Add Velocity For Physics Timestep Vs Tick",
                    &FirstPersonControllerComponentRequests::SetAddVelocityForTimestepVsTick)
                ->Event("Get Physics Timestep Scale Factor", &FirstPersonControllerComponentRequests::GetPhysicsTimestepScaleFactor)
                ->Event("Set Physics Timestep Scale Factor", &FirstPersonControllerComponentRequests::SetPhysicsTimestepScaleFactor)
                ->Event("Get Script Sets Target Velocity XY", &FirstPersonControllerComponentRequests::GetScriptSetsTargetVelocityXY)
                ->Event("Set Script Sets Target Velocity XY", &FirstPersonControllerComponentRequests::SetScriptSetsTargetVelocityXY)
                ->Event("Get Script Target XY Velocity", &FirstPersonControllerComponentRequests::GetScriptTargetVelocityXY)
                ->Event("Set Script Target XY Velocity", &FirstPersonControllerComponentRequests::SetScriptTargetVelocityXY)
                ->Event(
                    "Get Script Target XY Velocity Using World", &FirstPersonControllerComponentRequests::GetScriptTargetVelocityXYWorld)
                ->Event(
                    "Set Script Target XY Velocity Using World", &FirstPersonControllerComponentRequests::SetScriptTargetVelocityXYWorld)
                ->Event(
                    "Get Script Target XY Velocity Euler Angle",
                    &FirstPersonControllerComponentRequests::GetScriptTargetVelocityXYEulerAngle)
                ->Event("Get Corrected Velocity XY", &FirstPersonControllerComponentRequests::GetCorrectedVelocityXY)
                ->Event("Set Corrected Velocity XY", &FirstPersonControllerComponentRequests::SetCorrectedVelocityXY)
                ->Event("Get Corrected Velocity Z", &FirstPersonControllerComponentRequests::GetCorrectedVelocityZ)
                ->Event("Set Corrected Velocity Z", &FirstPersonControllerComponentRequests::SetCorrectedVelocityZ)
                ->Event("Get Apply Velocity XY", &FirstPersonControllerComponentRequests::GetApplyVelocityXY)
                ->Event("Set Apply Velocity XY", &FirstPersonControllerComponentRequests::SetApplyVelocityXY)
                ->Event("Get Next Likely Apply Velocity XY", &FirstPersonControllerComponentRequests::GetNextLikelyApplyVelocityXY)
                ->Event("Get Add Velocity Using World", &FirstPersonControllerComponentRequests::GetAddVelocityWorld)
                ->Event("Set Add Velocity Using World", &FirstPersonControllerComponentRequests::SetAddVelocityWorld)
                ->Event("Get Add Velocity Using Character Heading", &FirstPersonControllerComponentRequests::GetAddVelocityHeading)
                ->Event("Set Add Velocity Using Character Heading", &FirstPersonControllerComponentRequests::SetAddVelocityHeading)
                ->Event("Get Apply Velocity Z", &FirstPersonControllerComponentRequests::GetApplyVelocityZ)
                ->Event("Set Apply Velocity Z", &FirstPersonControllerComponentRequests::SetApplyVelocityZ)
                ->Event("Get Next Likely Apply Velocity Z", &FirstPersonControllerComponentRequests::GetNextLikelyApplyVelocityZ)
                ->Event("Get Enable Impulses", &FirstPersonControllerComponentRequests::GetEnableImpulses)
                ->Event("Set Enable Impulses", &FirstPersonControllerComponentRequests::SetEnableImpulses)
                ->Event("Get Use Friction For Deceleration", &FirstPersonControllerComponentRequests::GetImpulseDecelUsesFriction)
                ->Event("Set Use Friction For Deceleration", &FirstPersonControllerComponentRequests::SetImpulseDecelUsesFriction)
                ->Event("Get Linear Impulse", &FirstPersonControllerComponentRequests::GetLinearImpulse)
                ->Event("Set Linear Impulse", &FirstPersonControllerComponentRequests::SetLinearImpulse)
                ->Event("Apply Linear Impulse", &FirstPersonControllerComponentRequests::ApplyLinearImpulse)
                ->Event("Get Initial Velocity From Impulse", &FirstPersonControllerComponentRequests::GetInitVelocityFromImpulse)
                ->Event("Set Initial Velocity From Impulse", &FirstPersonControllerComponentRequests::SetInitVelocityFromImpulse)
                ->Event("Get Velocity From Impulse", &FirstPersonControllerComponentRequests::GetVelocityFromImpulse)
                ->Event("Set Velocity From Impulse", &FirstPersonControllerComponentRequests::SetVelocityFromImpulse)
                ->Event("Get Impulse Linear Damping", &FirstPersonControllerComponentRequests::GetImpulseLinearDamp)
                ->Event("Set Impulse Linear Damping", &FirstPersonControllerComponentRequests::SetImpulseLinearDamp)
                ->Event("Get Impulse Constant Deceleration", &FirstPersonControllerComponentRequests::GetImpulseConstantDecel)
                ->Event("Set Impulse Constant Deceleration", &FirstPersonControllerComponentRequests::SetImpulseConstantDecel)
                ->Event("Get Impulse Total Lerp Time", &FirstPersonControllerComponentRequests::GetImpulseTotalLerpTime)
                ->Event("Set Impulse Total Lerp Time", &FirstPersonControllerComponentRequests::SetImpulseTotalLerpTime)
                ->Event("Get Impulse Lerp Time", &FirstPersonControllerComponentRequests::GetImpulseLerpTime)
                ->Event("Set Impulse Lerp Time", &FirstPersonControllerComponentRequests::SetImpulseLerpTime)
                ->Event("Get Character Mass", &FirstPersonControllerComponentRequests::GetCharacterMass)
                ->Event("Set Character Mass", &FirstPersonControllerComponentRequests::SetCharacterMass)
                ->Event("Get Enable Character Hits", &FirstPersonControllerComponentRequests::GetEnableCharacterHits)
                ->Event("Set Enable Character Hits", &FirstPersonControllerComponentRequests::SetEnableCharacterHits)
                ->Event("Get Hit Radius Percentage Increase", &FirstPersonControllerComponentRequests::GetHitRadiusPercentageIncrease)
                ->Event("Set Hit Radius Percentage Increase", &FirstPersonControllerComponentRequests::SetHitRadiusPercentageIncrease)
                ->Event(
                    "Get Hit Radius Percentage Increase While Idle",
                    &FirstPersonControllerComponentRequests::GetHitRadiusPercentageIncreaseWhileIdle)
                ->Event(
                    "Set Hit Radius Percentage Increase While Idle",
                    &FirstPersonControllerComponentRequests::SetHitRadiusPercentageIncreaseWhileIdle)
                ->Event("Get Hit Height Percentage Increase", &FirstPersonControllerComponentRequests::GetHitHeightPercentageIncrease)
                ->Event("Set Hit Height Percentage Increase", &FirstPersonControllerComponentRequests::SetHitHeightPercentageIncrease)
                ->Event("Get Hit Extra Projection Percentage", &FirstPersonControllerComponentRequests::GetHitExtraProjectionPercentage)
                ->Event("Set Hit Extra Projection Percentage", &FirstPersonControllerComponentRequests::SetHitExtraProjectionPercentage)
                ->Event(
                    "Get Character Hit Collision Group Name", &FirstPersonControllerComponentRequests::GetCharacterHitCollisionGroupName)
                ->Event(
                    "Set Character Hit Collision Group By Name",
                    &FirstPersonControllerComponentRequests::SetCharacterHitCollisionGroupByName)
                ->Event("Get Character Hit By", &FirstPersonControllerComponentRequests::GetCharacterHitBy)
                ->Event("Set Character Hit By", &FirstPersonControllerComponentRequests::SetCharacterHitBy)
                ->Event("Get Character Hit EntityIds", &FirstPersonControllerComponentRequests::GetCharacterHitEntityIds)
                ->Event("Get Character Scene Query Hits", &FirstPersonControllerComponentRequests::GetCharacterSceneQueryHits)
                ->Event("Get Jump Initial Velocity", &FirstPersonControllerComponentRequests::GetJumpInitialVelocity)
                ->Event("Set Jump Initial Velocity", &FirstPersonControllerComponentRequests::SetJumpInitialVelocity)
                ->Event("Get Second Jump Initial Velocity", &FirstPersonControllerComponentRequests::GetJumpSecondInitialVelocity)
                ->Event("Set Second Jump Initial Velocity", &FirstPersonControllerComponentRequests::SetJumpSecondInitialVelocity)
                ->Event("Get Jump Requires Repress For Current Jump", &FirstPersonControllerComponentRequests::GetJumpReqRepress)
                ->Event("Set Jump Requires Repress For Current Jump", &FirstPersonControllerComponentRequests::SetJumpReqRepress)
                ->Event("Get Jump Repress Hold Causes Jump", &FirstPersonControllerComponentRequests::GetJumpRepressHoldCausesJump)
                ->Event("Set Jump Repress Hold Causes Jump", &FirstPersonControllerComponentRequests::SetJumpRepressHoldCausesJump)
                ->Event("Get Jump Held Keeps Jumping", &FirstPersonControllerComponentRequests::GetJumpHeldKeepsJumping)
                ->Event("Set Jump Held Keeps Jumping", &FirstPersonControllerComponentRequests::SetJumpHeldKeepsJumping)
                ->Event("Get Jump Held", &FirstPersonControllerComponentRequests::GetJumpHeld)
                ->Event("Set Jump Held", &FirstPersonControllerComponentRequests::SetJumpHeld)
                ->Event("Get Double Jump", &FirstPersonControllerComponentRequests::GetDoubleJump)
                ->Event("Set Double Jump", &FirstPersonControllerComponentRequests::SetDoubleJump)
                ->Event("Get Final Jump Performed", &FirstPersonControllerComponentRequests::GetFinalJumpPerformed)
                ->Event("Set Final Jump Performed", &FirstPersonControllerComponentRequests::SetFinalJumpPerformed)
                ->Event("Get Grounded Offset", &FirstPersonControllerComponentRequests::GetGroundedOffset)
                ->Event("Set Grounded Offset", &FirstPersonControllerComponentRequests::SetGroundedOffset)
                ->Event(
                    "Get Grounded Extra Offset Multiplayer Dynamic",
                    &FirstPersonControllerComponentRequests::GetGroundedExtraOffsetMultiplayerDynamic)
                ->Event(
                    "Set Grounded Extra Offset Multiplayer Dynamic",
                    &FirstPersonControllerComponentRequests::SetGroundedExtraOffsetMultiplayerDynamic)
                ->Event("Get Ground Close Offset", &FirstPersonControllerComponentRequests::GetGroundCloseOffset)
                ->Event("Set Ground Close Offset", &FirstPersonControllerComponentRequests::SetGroundCloseOffset)
                ->Event("Get Ground Close Coyote Time Offset", &FirstPersonControllerComponentRequests::GetGroundCloseCoyoteTimeOffset)
                ->Event("Set Ground Close Coyote Time Offset", &FirstPersonControllerComponentRequests::SetGroundCloseCoyoteTimeOffset)
                ->Event("Get Jump Hold Distance", &FirstPersonControllerComponentRequests::GetJumpHoldDistance)
                ->Event("Set Jump Hold Distance", &FirstPersonControllerComponentRequests::SetJumpHoldDistance)
                ->Event("Get Jump Head Hit Sphere Cast Offset", &FirstPersonControllerComponentRequests::GetJumpHeadSphereCastOffset)
                ->Event("Set Jump Head Hit Sphere Cast Offset", &FirstPersonControllerComponentRequests::SetJumpHeadSphereCastOffset)
                ->Event("Get Head Hit Sets Apogee", &FirstPersonControllerComponentRequests::GetHeadHitSetsApogee)
                ->Event("Set Head Hit Sets Apogee", &FirstPersonControllerComponentRequests::SetHeadHitSetsApogee)
                ->Event("Get Fell From Height", &FirstPersonControllerComponentRequests::GetFellFromHeight)
                ->Event("Set Fell From Height", &FirstPersonControllerComponentRequests::SetFellFromHeight)
                ->Event("Get Head Hit", &FirstPersonControllerComponentRequests::GetHeadHit)
                ->Event("Set Head Hit", &FirstPersonControllerComponentRequests::SetHeadHit)
                ->Event(
                    "Get Jump Head Ignore Dynamic Rigid Bodies",
                    &FirstPersonControllerComponentRequests::GetJumpHeadIgnoreDynamicRigidBodies)
                ->Event(
                    "Set Jump Head Ignore Dynamic Rigid Bodies",
                    &FirstPersonControllerComponentRequests::SetJumpHeadIgnoreDynamicRigidBodies)
                ->Event("Get Head Hit Collision Group Name", &FirstPersonControllerComponentRequests::GetHeadCollisionGroupName)
                ->Event("Set Head Hit Collision Group By Name", &FirstPersonControllerComponentRequests::SetHeadCollisionGroupByName)
                ->Event("Get Head Hit EntityIds", &FirstPersonControllerComponentRequests::GetHeadHitEntityIds)
                ->Event("Get Jump While Crouched", &FirstPersonControllerComponentRequests::GetJumpWhileCrouched)
                ->Event("Set Jump While Crouched", &FirstPersonControllerComponentRequests::SetJumpWhileCrouched)
                ->Event("Get Coyote Time", &FirstPersonControllerComponentRequests::GetCoyoteTime)
                ->Event("Set Coyote Time", &FirstPersonControllerComponentRequests::SetCoyoteTime)
                ->Event("Get Coyote Time No Gravity Active", &FirstPersonControllerComponentRequests::GetCoyoteTimeNoGravityActive)
                ->Event("Set Coyote Time No Gravity Active", &FirstPersonControllerComponentRequests::SetCoyoteTimeNoGravityActive)
                ->Event("Get Ungrounded Due To Jump", &FirstPersonControllerComponentRequests::GetUngroundedDueToJump)
                ->Event("Set Ungrounded Due To Jump", &FirstPersonControllerComponentRequests::SetUngroundedDueToJump)
                ->Event("Get Apply Gravity During Coyote", &FirstPersonControllerComponentRequests::GetApplyGravityDuringCoyoteTime)
                ->Event("Set Apply Gravity During Coyote", &FirstPersonControllerComponentRequests::SetApplyGravityDuringCoyoteTime)
                ->Event("Get Coyote Time Tracks Last Normal", &FirstPersonControllerComponentRequests::GetCoyoteTimeTracksLastNormal)
                ->Event("Set Coyote Time Tracks Last Normal", &FirstPersonControllerComponentRequests::SetCoyoteTimeTracksLastNormal)
                ->Event("Get Stand Prevented", &FirstPersonControllerComponentRequests::GetStandPrevented)
                ->Event("Set Stand Prevented", &FirstPersonControllerComponentRequests::SetStandPrevented)
                ->Event("Get Stand Ignore Dynamic Rigid Bodies", &FirstPersonControllerComponentRequests::GetStandIgnoreDynamicRigidBodies)
                ->Event("Set Stand Ignore Dynamic Rigid Bodies", &FirstPersonControllerComponentRequests::SetStandIgnoreDynamicRigidBodies)
                ->Event("Get Stand Collision Group Name", &FirstPersonControllerComponentRequests::GetStandCollisionGroupName)
                ->Event("Set Stand Collision Group By Name", &FirstPersonControllerComponentRequests::SetStandCollisionGroupByName)
                ->Event("Get Collision Group Name", &FirstPersonControllerComponentRequests::GetCollisionGroupName)
                ->Event("Get Stand Prevented EntityIds", &FirstPersonControllerComponentRequests::GetStandPreventedEntityIds)
                ->Event(
                    "Get Ground Sphere Casts Radius Percentage Increase",
                    &FirstPersonControllerComponentRequests::GetGroundSphereCastsRadiusPercentageIncrease)
                ->Event(
                    "Set Ground Sphere Casts Radius Percentage Increase",
                    &FirstPersonControllerComponentRequests::SetGroundSphereCastsRadiusPercentageIncrease)
                ->Event(
                    "Get Ground Close Coyote Time Radius Percentage Increase",
                    &FirstPersonControllerComponentRequests::GetGroundCloseCoyoteTimeRadiusPercentageIncrease)
                ->Event(
                    "Set Ground Close Coyote Time Radius Percentage Increase",
                    &FirstPersonControllerComponentRequests::SetGroundCloseCoyoteTimeRadiusPercentageIncrease)
                ->Event("Get Max Grounded Angle Degrees", &FirstPersonControllerComponentRequests::GetMaxGroundedAngleDegrees)
                ->Event("Set Max Grounded Angle Degrees", &FirstPersonControllerComponentRequests::SetMaxGroundedAngleDegrees)
                ->Event("Get Top Walk Speed", &FirstPersonControllerComponentRequests::GetTopWalkSpeed)
                ->Event("Set Top Walk Speed", &FirstPersonControllerComponentRequests::SetTopWalkSpeed)
                ->Event("Get Walk Acceleration", &FirstPersonControllerComponentRequests::GetWalkAcceleration)
                ->Event("Set Walk Acceleration", &FirstPersonControllerComponentRequests::SetWalkAcceleration)
                ->Event("Get Total Lerp Time", &FirstPersonControllerComponentRequests::GetTotalLerpTime)
                ->Event("Set Total Lerp Time", &FirstPersonControllerComponentRequests::SetTotalLerpTime)
                ->Event("Get Lerp Time", &FirstPersonControllerComponentRequests::GetLerpTime)
                ->Event("Set Lerp Time", &FirstPersonControllerComponentRequests::SetLerpTime)
                ->Event("Get Deceleration Factor", &FirstPersonControllerComponentRequests::GetDecelerationFactor)
                ->Event("Set Deceleration Factor", &FirstPersonControllerComponentRequests::SetDecelerationFactor)
                ->Event("Get Opposing Direction Deceleration Factor", &FirstPersonControllerComponentRequests::GetOpposingDecel)
                ->Event("Set Opposing Direction Deceleration Factor", &FirstPersonControllerComponentRequests::SetOpposingDecel)
                ->Event("Get Accelerating Via First Person Controller", &FirstPersonControllerComponentRequests::GetAccelerating)
                ->Event("Get Deceleration Factor Applied", &FirstPersonControllerComponentRequests::GetDecelerationFactorApplied)
                ->Event(
                    "Get Opposing Direction Deceleration Factor Applied",
                    &FirstPersonControllerComponentRequests::GetOpposingDecelFactorApplied)
                ->Event("Get Instant Velocity Rotation", &FirstPersonControllerComponentRequests::GetInstantVelocityRotation)
                ->Event("Set Instant Velocity Rotation", &FirstPersonControllerComponentRequests::SetInstantVelocityRotation)
                ->Event("Get Velocity XY Ignores Obstacles", &FirstPersonControllerComponentRequests::GetVelocityXYIgnoresObstacles)
                ->Event("Set Velocity XY Ignores Obstacles", &FirstPersonControllerComponentRequests::SetVelocityXYIgnoresObstacles)
                ->Event("Get Gravity Ignores Obstacles", &FirstPersonControllerComponentRequests::GetGravityIgnoresObstacles)
                ->Event("Set Gravity Ignores Obstacles", &FirstPersonControllerComponentRequests::SetGravityIgnoresObstacles)
                ->Event("Get Positive Z Velocity Ignores Obstacles", &FirstPersonControllerComponentRequests::GetPosZIgnoresObstacles)
                ->Event("Set Positive Z Velocity Ignores Obstacles", &FirstPersonControllerComponentRequests::SetPosZIgnoresObstacles)
                ->Event(
                    "Get Jump Allowed When Gravity Prevented By Obstacle",
                    &FirstPersonControllerComponentRequests::GetJumpAllowedWhenGravityPrevented)
                ->Event(
                    "Set Jump Allowed When Gravity Prevented By Obstacle",
                    &FirstPersonControllerComponentRequests::SetJumpAllowedWhenGravityPrevented)
                ->Event("Get Ran Into Something", &FirstPersonControllerComponentRequests::GetVelocityXYObstructed)
                ->Event("Set Ran Into Something", &FirstPersonControllerComponentRequests::SetVelocityXYObstructed)
                ->Event("Get Gravity Prevented By Obstacle", &FirstPersonControllerComponentRequests::GetGravityPrevented)
                ->Event("Set Gravity Prevented By Obstacle", &FirstPersonControllerComponentRequests::SetGravityPrevented)
                ->Event("Get Sprint Scale Forward", &FirstPersonControllerComponentRequests::GetSprintScaleForward)
                ->Event("Set Sprint Scale Forward", &FirstPersonControllerComponentRequests::SetSprintScaleForward)
                ->Event("Get Sprint Scale Back", &FirstPersonControllerComponentRequests::GetSprintScaleBack)
                ->Event("Set Sprint Scale Back", &FirstPersonControllerComponentRequests::SetSprintScaleBack)
                ->Event("Get Sprint Scale Left", &FirstPersonControllerComponentRequests::GetSprintScaleLeft)
                ->Event("Set Sprint Scale Left", &FirstPersonControllerComponentRequests::SetSprintScaleLeft)
                ->Event("Get Sprint Scale Right", &FirstPersonControllerComponentRequests::GetSprintScaleRight)
                ->Event("Set Sprint Scale Right", &FirstPersonControllerComponentRequests::SetSprintScaleRight)
                ->Event("Get Sprint Acceleration Scale", &FirstPersonControllerComponentRequests::GetSprintAccelScale)
                ->Event("Set Sprint Acceleration Scale", &FirstPersonControllerComponentRequests::SetSprintAccelScale)
                ->Event("Get Sprint Accumulated Acceleration", &FirstPersonControllerComponentRequests::GetSprintAccumulatedAccel)
                ->Event("Set Sprint Accumulated Acceleration", &FirstPersonControllerComponentRequests::SetSprintAccumulatedAccel)
                ->Event("Get Sprint Max Time", &FirstPersonControllerComponentRequests::GetSprintMaxTime)
                ->Event("Set Sprint Max Time", &FirstPersonControllerComponentRequests::SetSprintMaxTime)
                ->Event("Get Sprint Held Time", &FirstPersonControllerComponentRequests::GetSprintHeldTime)
                ->Event("Set Sprint Held Time", &FirstPersonControllerComponentRequests::SetSprintHeldTime)
                ->Event("Get Sprint Regeneration Rate", &FirstPersonControllerComponentRequests::GetSprintRegenRate)
                ->Event("Set Sprint Regeneration Rate", &FirstPersonControllerComponentRequests::SetSprintRegenRate)
                ->Event("Get Stamina Percentage", &FirstPersonControllerComponentRequests::GetStaminaPercentage)
                ->Event("Set Stamina Percentage", &FirstPersonControllerComponentRequests::SetStaminaPercentage)
                ->Event("Get Stamina Increasing", &FirstPersonControllerComponentRequests::GetStaminaIncreasing)
                ->Event("Get Stamina Decreasing", &FirstPersonControllerComponentRequests::GetStaminaDecreasing)
                ->Event("Get Sprint Uses Stamina", &FirstPersonControllerComponentRequests::GetSprintUsesStamina)
                ->Event("Set Sprint Uses Stamina", &FirstPersonControllerComponentRequests::SetSprintUsesStamina)
                ->Event("Get Regenerate Stamina Automatically", &FirstPersonControllerComponentRequests::GetRegenerateStaminaAutomatically)
                ->Event("Set Regenerate Stamina Automatically", &FirstPersonControllerComponentRequests::SetRegenerateStaminaAutomatically)
                ->Event("Get Sprinting", &FirstPersonControllerComponentRequests::GetSprinting)
                ->Event("Get Sprint Total Cooldown Time", &FirstPersonControllerComponentRequests::GetSprintTotalCooldownTime)
                ->Event("Set Sprint Total Cooldown Time", &FirstPersonControllerComponentRequests::SetSprintTotalCooldownTime)
                ->Event("Get Sprint Cooldown Timer", &FirstPersonControllerComponentRequests::GetSprintCooldownTimer)
                ->Event("Set Sprint Cooldown Timer", &FirstPersonControllerComponentRequests::SetSprintCooldownTimer)
                ->Event("Get Sprint Pause Time", &FirstPersonControllerComponentRequests::GetSprintPauseTime)
                ->Event("Set Sprint Pause Time", &FirstPersonControllerComponentRequests::SetSprintPauseTime)
                ->Event("Get Sprint Pause", &FirstPersonControllerComponentRequests::GetSprintPause)
                ->Event("Set Sprint Pause", &FirstPersonControllerComponentRequests::SetSprintPause)
                ->Event("Get Sprint Backwards", &FirstPersonControllerComponentRequests::GetSprintBackwards)
                ->Event("Set Sprint Backwards", &FirstPersonControllerComponentRequests::SetSprintBackwards)
                ->Event("Get Sprint While Crouched", &FirstPersonControllerComponentRequests::GetSprintWhileCrouched)
                ->Event("Set Sprint While Crouched", &FirstPersonControllerComponentRequests::SetSprintWhileCrouched)
                ->Event("Get Sprint In Air", &FirstPersonControllerComponentRequests::GetSprintInAir)
                ->Event("Set Sprint In Air", &FirstPersonControllerComponentRequests::SetSprintInAir)
                ->Event("Get Sprint Enable Toggle", &FirstPersonControllerComponentRequests::GetSprintEnableToggle)
                ->Event("Set Sprint Enable Toggle", &FirstPersonControllerComponentRequests::SetSprintEnableToggle)
                ->Event("Get Sprint Toggle Automatically", &FirstPersonControllerComponentRequests::GetSprintToggleAutomatically)
                ->Event("Set Sprint Toggle Automatically", &FirstPersonControllerComponentRequests::SetSprintToggleAutomatically)
                ->Event("Get Sprint Auto Toggle Out of Crouch", &FirstPersonControllerComponentRequests::GetSprintAutoToggleOutOfCrouch)
                ->Event("Set Sprint Auto Toggle Out of Crouch", &FirstPersonControllerComponentRequests::SetSprintAutoToggleOutOfCrouch)
                ->Event("Get Sprint Via Script", &FirstPersonControllerComponentRequests::GetSprintViaScript)
                ->Event("Set Sprint Via Script", &FirstPersonControllerComponentRequests::SetSprintViaScript)
                ->Event("Get Enable Disable Sprint", &FirstPersonControllerComponentRequests::GetSprintEnableDisable)
                ->Event("Set Enable Disable Sprint", &FirstPersonControllerComponentRequests::SetSprintEnableDisable)
                ->Event("Get Crouching", &FirstPersonControllerComponentRequests::GetCrouching)
                ->Event("Set Crouching", &FirstPersonControllerComponentRequests::SetCrouching)
                ->Event("Get Crouched", &FirstPersonControllerComponentRequests::GetCrouched)
                ->Event("Get Standing", &FirstPersonControllerComponentRequests::GetStanding)
                ->Event("Get Crouched Percentage", &FirstPersonControllerComponentRequests::GetCrouchedPercentage)
                ->Event("Get Crouch Script Locked", &FirstPersonControllerComponentRequests::GetCrouchScriptLocked)
                ->Event("Set Crouch Script Locked", &FirstPersonControllerComponentRequests::SetCrouchScriptLocked)
                ->Event("Get Crouch Scale", &FirstPersonControllerComponentRequests::GetCrouchScale)
                ->Event("Set Crouch Scale", &FirstPersonControllerComponentRequests::SetCrouchScale)
                ->Event("Get Crouch Acceleration Scale", &FirstPersonControllerComponentRequests::GetCrouchAccelScale)
                ->Event("Set Crouch Acceleration Scale", &FirstPersonControllerComponentRequests::SetCrouchAccelScale)
                ->Event("Get Crouch Distance", &FirstPersonControllerComponentRequests::GetCrouchDistance)
                ->Event("Set Crouch Distance", &FirstPersonControllerComponentRequests::SetCrouchDistance)
                ->Event("Get Crouching Down Move", &FirstPersonControllerComponentRequests::GetCrouchingDownMove)
                ->Event("Get Standing Up Move", &FirstPersonControllerComponentRequests::GetStandingUpMove)
                ->Event("Get Crouch Enable Toggle", &FirstPersonControllerComponentRequests::GetCrouchEnableToggle)
                ->Event("Set Crouch Enable Toggle", &FirstPersonControllerComponentRequests::SetCrouchEnableToggle)
                ->Event("Get Crouch Jump Causes Standing", &FirstPersonControllerComponentRequests::GetCrouchJumpCausesStanding)
                ->Event("Set Crouch Jump Causes Standing", &FirstPersonControllerComponentRequests::SetCrouchJumpCausesStanding)
                ->Event("Get Crouch Pend Jumps", &FirstPersonControllerComponentRequests::GetCrouchPendJumps)
                ->Event("Set Crouch Pend Jumps", &FirstPersonControllerComponentRequests::SetCrouchPendJumps)
                ->Event("Get Crouch Sprint Causes Standing", &FirstPersonControllerComponentRequests::GetCrouchSprintCausesStanding)
                ->Event("Set Crouch Sprint Causes Standing", &FirstPersonControllerComponentRequests::SetCrouchSprintCausesStanding)
                ->Event(
                    "Get Crouch Priority When Sprint Pressed", &FirstPersonControllerComponentRequests::GetCrouchPriorityWhenSprintPressed)
                ->Event(
                    "Set Crouch Priority When Sprint Pressed", &FirstPersonControllerComponentRequests::SetCrouchPriorityWhenSprintPressed)
                ->Event("Get Crouch When Not Grounded", &FirstPersonControllerComponentRequests::GetCrouchWhenNotGrounded)
                ->Event("Set Crouch When Not Grounded", &FirstPersonControllerComponentRequests::SetCrouchWhenNotGrounded)
                ->Event("Get Crouch Down Proportional Gain", &FirstPersonControllerComponentRequests::GetCrouchDownProportionalGain)
                ->Event("Set Crouch Down Proportional Gain", &FirstPersonControllerComponentRequests::SetCrouchDownProportionalGain)
                ->Event("Get Crouch Down Integral Gain", &FirstPersonControllerComponentRequests::GetCrouchDownIntegralGain)
                ->Event("Set Crouch Down Integral Gain", &FirstPersonControllerComponentRequests::SetCrouchDownIntegralGain)
                ->Event("Get Crouch Down Derivative Gain", &FirstPersonControllerComponentRequests::GetCrouchDownDerivativeGain)
                ->Event("Set Crouch Down Derivative Gain", &FirstPersonControllerComponentRequests::SetCrouchDownDerivativeGain)
                ->Event("Get Crouch Down Integral Windup Limit", &FirstPersonControllerComponentRequests::GetCrouchDownIntegralWindupLimit)
                ->Event("Set Crouch Down Integral Windup Limit", &FirstPersonControllerComponentRequests::SetCrouchDownIntegralWindupLimit)
                ->Event(
                    "Get Crouch Down Derivative Filter Alpha", &FirstPersonControllerComponentRequests::GetCrouchDownDerivativeFilterAlpha)
                ->Event(
                    "Set Crouch Down Derivative Filter Alpha", &FirstPersonControllerComponentRequests::SetCrouchDownDerivativeFilterAlpha)
                ->Event("Get Crouch Down Derivative Mode", &FirstPersonControllerComponentRequests::GetCrouchDownDerivativeMode)
                ->Event("Set Crouch Down Derivative Mode", &FirstPersonControllerComponentRequests::SetCrouchDownDerivativeMode)
                ->Event("Get Stand Up Proportional Gain", &FirstPersonControllerComponentRequests::GetStandUpProportionalGain)
                ->Event("Set Stand Up Proportional Gain", &FirstPersonControllerComponentRequests::SetStandUpProportionalGain)
                ->Event("Get Stand Up Integral Gain", &FirstPersonControllerComponentRequests::GetStandUpIntegralGain)
                ->Event("Set Stand Up Integral Gain", &FirstPersonControllerComponentRequests::SetStandUpIntegralGain)
                ->Event("Get Stand Up Derivative Gain", &FirstPersonControllerComponentRequests::GetStandUpDerivativeGain)
                ->Event("Set Stand Up Derivative Gain", &FirstPersonControllerComponentRequests::SetStandUpDerivativeGain)
                ->Event("Get Stand Up Integral Windup Limit", &FirstPersonControllerComponentRequests::GetStandUpIntegralWindupLimit)
                ->Event("Set Stand Up Integral Windup Limit", &FirstPersonControllerComponentRequests::SetStandUpIntegralWindupLimit)
                ->Event("Get Stand Up Derivative Filter Alpha", &FirstPersonControllerComponentRequests::GetStandUpDerivativeFilterAlpha)
                ->Event("Set Stand Up Derivative Filter Alpha", &FirstPersonControllerComponentRequests::SetStandUpDerivativeFilterAlpha)
                ->Event("Get Stand Up Derivative Mode", &FirstPersonControllerComponentRequests::GetStandUpDerivativeMode)
                ->Event("Set Stand Up Derivative Mode", &FirstPersonControllerComponentRequests::SetStandUpDerivativeMode)
                ->Event(
                    "Get Enable Camera And Character Rotation", &FirstPersonControllerComponentRequests::GetEnableCameraCharacterRotation)
                ->Event(
                    "Set Enable Camera And Character Rotation", &FirstPersonControllerComponentRequests::SetEnableCameraCharacterRotation)
                ->Event(
                    "Get Character And Camera Yaw Sensitivity",
                    &FirstPersonControllerComponentRequests::GetCharacterAndCameraYawSensitivity)
                ->Event(
                    "Set Character And Camera Yaw Sensitivity",
                    &FirstPersonControllerComponentRequests::SetCharacterAndCameraYawSensitivity)
                ->Event("Get Camera Pitch Sensitivity", &FirstPersonControllerComponentRequests::GetCameraPitchSensitivity)
                ->Event("Set Camera Pitch Sensitivity", &FirstPersonControllerComponentRequests::SetCameraPitchSensitivity)
                ->Event("Get Camera Pitch Max Angle Radians", &FirstPersonControllerComponentRequests::GetCameraPitchMaxAngleRadians)
                ->Event("Set Camera Pitch Max Angle Radians", &FirstPersonControllerComponentRequests::SetCameraPitchMaxAngleRadians)
                ->Event("Get Camera Pitch Max Angle Degrees", &FirstPersonControllerComponentRequests::GetCameraPitchMaxAngleDegrees)
                ->Event("Set Camera Pitch Max Angle Degrees", &FirstPersonControllerComponentRequests::SetCameraPitchMaxAngleDegrees)
                ->Event("Get Camera Pitch Min Angle Radians", &FirstPersonControllerComponentRequests::GetCameraPitchMinAngleRadians)
                ->Event("Set Camera Pitch Min Angle Radians", &FirstPersonControllerComponentRequests::SetCameraPitchMinAngleRadians)
                ->Event("Get Camera Pitch Min Angle Degrees", &FirstPersonControllerComponentRequests::GetCameraPitchMinAngleDegrees)
                ->Event("Set Camera Pitch Min Angle Degrees", &FirstPersonControllerComponentRequests::SetCameraPitchMinAngleDegrees)
                ->Event("Get Camera Rotation Damp Factor", &FirstPersonControllerComponentRequests::GetCameraRotationDampFactor)
                ->Event("Set Camera Rotation Damp Factor", &FirstPersonControllerComponentRequests::SetCameraRotationDampFactor)
                ->Event(
                    "Get Character Transform Interface Pointer", &FirstPersonControllerComponentRequests::GetCharacterTransformInterfacePtr)
                ->Event("Get Character Transform", &FirstPersonControllerComponentRequests::GetCharacterTransform)
                ->Event("Set Character Transform", &FirstPersonControllerComponentRequests::SetCharacterTransform)
                ->Event("Get Character World Translation", &FirstPersonControllerComponentRequests::GetCharacterWorldTranslation)
                ->Event("Set Character World Translation", &FirstPersonControllerComponentRequests::SetCharacterWorldTranslation)
                ->Event("Update Character And Camera Yaw", &FirstPersonControllerComponentRequests::UpdateCharacterAndCameraYaw)
                ->Event("Update Camera Pitch", &FirstPersonControllerComponentRequests::UpdateCameraPitch)
                ->Event("Get Character Heading", &FirstPersonControllerComponentRequests::GetHeading)
                ->Event("Set Character Heading For Tick", &FirstPersonControllerComponentRequests::SetHeadingForTick)
                ->Event("Get Camera Pitch", &FirstPersonControllerComponentRequests::GetPitch)
                ->Event("Get Camera Yaw", &FirstPersonControllerComponentRequests::GetYaw)
                ->Event("Get Look Direction", &FirstPersonControllerComponentRequests::GetLookDirection)
                ->Event("Get Is Autonomous Client", &FirstPersonControllerComponentRequests::GetIsAutonomousClient)
                ->Event("Set Is Autonomous Client", &FirstPersonControllerComponentRequests::SetIsAutonomousClient)
                ->Event("Get Is Server", &FirstPersonControllerComponentRequests::GetIsServer)
                ->Event("Set Is Server", &FirstPersonControllerComponentRequests::SetIsServer)
                ->Event("Get Is Host", &FirstPersonControllerComponentRequests::GetIsHost)
                ->Event("Set Is Host", &FirstPersonControllerComponentRequests::SetIsHost)
                ->Event("Get Is Net Bot", &FirstPersonControllerComponentRequests::GetIsNetBot)
                ->Event("Set Is Net Bot", &FirstPersonControllerComponentRequests::SetIsNetBot)
                ->Event("Get Other Player EntityIds", &FirstPersonControllerComponentRequests::GetOtherPlayerEntityIds)
                ->Event("Get Net Bot EntityIds", &FirstPersonControllerComponentRequests::GetNetBotEntityIds)
                ->Event("Get NetworkFPC Allow Action Inputs", &FirstPersonControllerComponentRequests::GetNetworkFPCAllowActionInputs)
                ->Event("Set NetworkFPC Allow Action Inputs", &FirstPersonControllerComponentRequests::SetNetworkFPCAllowActionInputs)
                ->Event("Get NetworkFPC Allow Rotation Inputs", &FirstPersonControllerComponentRequests::GetNetworkFPCAllowRotationInputs)
                ->Event("Set NetworkFPC Allow Rotation Inputs", &FirstPersonControllerComponentRequests::SetNetworkFPCAllowRotationInputs)
                ->Event("Get NetworkFPC Host Time Ms", &FirstPersonControllerComponentRequests::GetNetworkFPCHostTimeMs)
                ->Event("Get Locally Enable NetworkFPC", &FirstPersonControllerComponentRequests::GetLocallyEnableNetworkFPC)
                ->Event("Set Locally Enable NetworkFPC", &FirstPersonControllerComponentRequests::SetLocallyEnableNetworkFPC)
                ->Event("Ignore Inputs", &FirstPersonControllerComponentRequests::IgnoreInputs)
                ->Event("Not Autonomous So Disconnect", &FirstPersonControllerComponentRequests::NotAutonomousSoDisconnect);

            bc->Class<FirstPersonControllerComponent>("First Person Controller")
                ->Method("Create Ellipse Scaled Vector2", &CreateEllipseScaledVector)
                ->Method("Tilt Vector2 Using XcrossY Direction", &TiltVectorXCrossY)
                ->Method("Set Do Not Update On Parent Changed Behavior", &SetParentChangeDoNotUpdate)
                ->Method("Set Update On Parent Changed Behavior", &SetParentChangeUpdate)
                ->Method("Get On Parent Changed Behavior", &GetParentChangeBehavior)
                ->Method("Get Vector Angles Between Vectors Radians", &GetVectorAnglesBetweenVectorsRadians)
                ->Method("Get Vector Angles Between Vectors Degrees", &GetVectorAnglesBetweenVectorsDegrees)
                ->Method("Slerp Headings", &SlerpHeadings)
                ->Method("Convert Vector To Heading", &ConvertVectorToHeading)
                ->Method("Get Scene Query Hit Simulated Body Handle", &GetSceneQueryHitSimulatedBodyHandle)
                ->Method("Get Scene Query Hit Is In Group Name", &GetSceneQueryHitIsInGroupName)
                ->Method("Get Layer Name Is In Group Name", &GetLayerNameIsInGroupName)
                ->Method("Get Scene Query Hit Layer Name", &GetSceneQueryHitLayerName)
                ->Method("Get Scene Query Hit Result Flags", &GetSceneQueryHitResultFlags)
                ->Method("Get Scene Query Hit EntityId", &GetSceneQueryHitEntityId)
                ->Method("Get Scene Query Hit Normal", &GetSceneQueryHitNormal)
                ->Method("Get Scene Query Hit Position", &GetSceneQueryHitPosition)
                ->Method("Get Scene Query Hit Distance", &GetSceneQueryHitDistance)
                ->Method("Get Scene Query Hit MaterialId", &GetSceneQueryHitMaterialId)
                ->Method("Get Scene Query Hit Material Pointer", &GetSceneQueryHitMaterialPtr)
                ->Method("Get Scene Query Hit Material Asset", &GetSceneQueryHitMaterialAsset)
                ->Method("Get Scene Query Hit Material Asset Id", &GetSceneQueryHitMaterialAssetId)
                ->Method("Get Scene Query Hit Dynamic Friction", &GetSceneQueryHitDynamicFriction)
                ->Method("Get Scene Query Hit Static Friction", &GetSceneQueryHitStaticFriction)
                ->Method("Get Scene Query Hit Restitution", &GetSceneQueryHitRestitution)
                ->Method("Get Scene Query Hit Shape Pointer", &GetSceneQueryHitShapePtr)
                ->Method("Get Player EntityIds On Server", &GetPlayerEntityIdsOnServer)
                ->Method("Get Player String NetEntityIds On Server", &GetPlayerStringNetEntityIdsOnServer)
                ->Method("Get Player NetEntityId Strings", &GetPlayerNetEntityIdStrings)
                ->Method("Get Bot EntityIds On Server", &GetNetBotEntityIdsOnServer)
                ->Method("Get Bot String NetEntityIds On Server", &GetBotStringNetEntityIdsOnServer)
                ->Method("Get Bot NetEntityId Strings", &GetBotNetEntityIdStrings)
                ->Method("Get Autonomous Client Or Host EntityId", &GetAutonomousClientOrHostEntityId)
                ->Method("Get Is Using Host", &GetIsUsingHost)
                ->Method("Get Is Networking Active", &GetIsNetworkingActive)
                ->Method("Get Is In Editor", &GetIsInEditor)
#ifdef NETWORKFPC
                ->Method("Get NetEntityId String By EntityId", &GetStringNetEntityIdById)
                ->Method("Get NetEntityId By EntityId", &GetNetEntityIdById)
                ->Method("Get EntityId By NetEntityId", &GetEntityIdByNetId)
                ->Method("Get EntityId By NetEntityId String", &GetEntityIdByStringNetId)
#endif
                ->RequestBus("FirstPersonControllerComponentRequestBus");
        }
    }

    void FirstPersonControllerComponent::Activate()
    {
        if (m_addVelocityForTimestepVsTick)
        {
            Physics::DefaultWorldBus::BroadcastResult(m_attachedSceneHandle, &Physics::DefaultWorldRequests::GetDefaultSceneHandle);
            if (m_attachedSceneHandle == AzPhysics::InvalidSceneHandle)
            {
                AZ_Error("First Person Controller Component", false, "Failed to retrieve default scene.");
                return;
            }

            m_sceneSimulationStartHandler = AzPhysics::SceneEvents::OnSceneSimulationStartHandler(
                [this]([[maybe_unused]] AzPhysics::SceneHandle sceneHandle, float fixedDeltaTime)
                {
                    OnSceneSimulationStart(fixedDeltaTime);
                },
                aznumeric_cast<int32_t>(AzPhysics::SceneEvents::PhysicsStartFinishSimulationPriority::Physics));

            m_sceneSimulationFinishHandler = AzPhysics::SceneEvents::OnSceneSimulationFinishHandler(
                [this]([[maybe_unused]] AzPhysics::SceneHandle sceneHandle, [[maybe_unused]] float fixedDeltaTime)
                {
                    OnSceneSimulationFinish(fixedDeltaTime);
                },
                aznumeric_cast<int32_t>(AzPhysics::SceneEvents::PhysicsStartFinishSimulationPriority::Physics));

            auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();

            if (sceneInterface != nullptr)
            {
                sceneInterface->RegisterSceneSimulationStartHandler(m_attachedSceneHandle, m_sceneSimulationStartHandler);
                sceneInterface->RegisterSceneSimulationFinishHandler(m_attachedSceneHandle, m_sceneSimulationFinishHandler);
            }
        }

        Physics::CharacterNotificationBus::Handler::BusConnect(GetEntityId());
        Physics::CollisionRequestBus::BroadcastResult(
            m_standCollisionGroup, &Physics::CollisionRequests::GetCollisionGroupById, m_standCollisionGroupId);
        Physics::CollisionRequestBus::BroadcastResult(
            m_groundedCollisionGroup, &Physics::CollisionRequests::GetCollisionGroupById, m_groundedCollisionGroupId);
        Physics::CollisionRequestBus::BroadcastResult(
            m_headCollisionGroup, &Physics::CollisionRequests::GetCollisionGroupById, m_headCollisionGroupId);
        Physics::CollisionRequestBus::BroadcastResult(
            m_characterHitCollisionGroup, &Physics::CollisionRequests::GetCollisionGroupById, m_characterHitCollisionGroupId);

        UpdateJumpMaxHoldTime();

        AssignConnectInputEvents();

        Camera::CameraNotificationBus::Handler::BusConnect();

        InputChannelEventListener::Connect();
        AZStd::shared_ptr<AzFramework::InputChannelEventFilterInclusionList> filter;
        AzFramework::InputChannelEventListener::SetFilter(filter);

        FirstPersonControllerComponentRequestBus::Handler::BusConnect(GetEntityId());

        if (m_cameraEntityId.IsValid())
            AZ::EntityBus::Handler::BusConnect(m_cameraEntityId);

        AZ::TickBus::Handler::BusConnect();
#ifdef NETWORKFPC
        NetworkFPCControllerNotificationBus::Handler::BusConnect(GetEntityId());
#endif

        m_prevNTicksGrounded.resize(m_numTicksRecentGrounded);

        // Initialize PID controllers
        m_crouchDownPidController = PidController<float>(
            m_crouchDownProportionalGain,
            m_crouchDownIntegralGain,
            m_crouchDownDerivativeGain,
            m_crouchDownIntegralWindupLimit,
            m_crouchDownDerivativeFilterAlpha,
            m_crouchDownDerivativeMode);

        m_standUpPidController = PidController<float>(
            m_standUpProportionalGain,
            m_standUpIntegralGain,
            m_standUpDerivativeGain,
            m_standUpIntegralWindupLimit,
            m_standUpDerivativeFilterAlpha,
            m_standUpDerivativeMode);
    }

    void FirstPersonControllerComponent::OnCharacterActivated([[maybe_unused]] const AZ::EntityId& entityId)
    {
        Physics::CharacterNotificationBus::Handler::BusDisconnect();

        // Get all of the children
        AZ::TransformBus::EventResult(m_children, GetEntityId(), &AZ::TransformBus::Events::GetChildren);

        // Obtain the PhysX Character Controller's capsule height and radius
        // and use those dimensions for the ground detection shapecast capsule
        PhysX::CharacterControllerRequestBus::EventResult(
            m_capsuleHeight, GetEntityId(), &PhysX::CharacterControllerRequestBus::Events::GetHeight);
        PhysX::CharacterControllerRequestBus::EventResult(
            m_capsuleRadius, GetEntityId(), &PhysX::CharacterControllerRequestBus::Events::GetRadius);
        Physics::CharacterRequestBus::EventResult(
            m_maxGroundedAngleDegrees, GetEntityId(), &Physics::CharacterRequestBus::Events::GetSlopeLimitDegrees);

        m_capsuleCurrentHeight = m_capsuleHeight;

        // Clamp crouch distance to capsule height minus twice the radius
        SetCrouchDistance(m_crouchDistance);

        // Set the max grounded angle to be slightly greater than the PhysX Character Controller's
        // maximum slope angle value in the editor
        m_maxGroundedAngleDegrees += 0.01f;

        Physics::CharacterRequestBus::Event(
            GetEntityId(), &Physics::CharacterRequestBus::Events::SetSlopeLimitDegrees, m_maxGroundedAngleDegrees);

        // If using coyote time with gravity not applied then check if the character isn't grounded when activated
        // and if they're not then set m_ungroundedDueToJump to true to prevent the character from floating when activated
        if (m_coyoteTime > 0.f && !m_applyGravityDuringCoyoteTime)
        {
            CheckGrounded(0.f);
            if (!m_grounded)
                m_ungroundedDueToJump = true;
        }

        // Set the sprint pause time based on whether the cooldown time or the max consecutive sprint time is longer
        // This number can be altered using the RequestBus
        m_sprintPauseTime = (m_sprintTotalCooldownTime > m_sprintMaxTime) ? 0.f : 0.1f * m_sprintTotalCooldownTime;

        FirstPersonControllerComponentNotificationBus::Broadcast(
            &FirstPersonControllerComponentNotificationBus::Events::OnFPCActivated, GetEntityId());

        if (m_networkFPCControllerObject != nullptr && (m_isServer || m_isHost))
        {
            GetPlayerStringNetEntityIdsOnServer();
            GetBotStringNetEntityIdsOnServer();
#ifdef NETWORKFPC
            m_networkFPCControllerObject->SetBotStringNetEntityIds(m_botStringNetEntityIds);
            m_networkFPCControllerObject->SetPlayerStringNetEntityIds(m_playerStringNetEntityIds);
#endif
        }
        else if (m_isNetBot && (m_isServer || m_isHost))
            GetBotStringNetEntityIdsOnServer();
    }

    void FirstPersonControllerComponent::OnChildAdded(AZ::EntityId childId)
    {
        m_children.push_back(childId);
    }

    void FirstPersonControllerComponent::OnChildRemoved(AZ::EntityId childId)
    {
        AZStd::erase(m_children, childId);
    }

    void FirstPersonControllerComponent::Deactivate()
    {
        InputEventNotificationBus::MultiHandler::BusDisconnect();
        AZ::TickBus::Handler::BusDisconnect();
#ifdef NETWORKFPC
        NetworkFPCControllerNotificationBus::Handler::BusDisconnect();
#endif
        InputChannelEventListener::Disconnect();
        FirstPersonControllerComponentRequestBus::Handler::BusDisconnect();
        if (m_isServer || m_isHost)
        {
            GetPlayerStringNetEntityIdsOnServer();
            GetBotStringNetEntityIdsOnServer();
        }
        else if (m_isNetBot && (m_isServer || m_isHost))
            GetBotStringNetEntityIdsOnServer();

        Camera::CameraNotificationBus::Handler::BusDisconnect();
        AZ::EntityBus::Handler::BusDisconnect();

        if (m_addVelocityForTimestepVsTick)
        {
            m_attachedSceneHandle = AzPhysics::InvalidSceneHandle;
            m_sceneSimulationStartHandler.Disconnect();
            m_sceneSimulationFinishHandler.Disconnect();
        }

        m_activeCameraEntity = nullptr;
    }

    void FirstPersonControllerComponent::OnEntityActivated([[maybe_unused]] const AZ::EntityId& entityId)
    {
        // Get access to the NetworkFPC object and its member
#ifdef NETWORKFPC
        const AZ::Entity* entity = GetEntity();
        m_networkFPCObject = entity->FindComponent<NetworkFPC>();
        m_networkFPCBotAnimationObject = entity->FindComponent<NetworkFPCBotAnimation>();
#endif

        // Determine if the NetworkFPC is enabled
        if (m_networkFPCObject != nullptr || m_networkFPCBotAnimationObject != nullptr
#ifdef NETWORKFPC
            || GetIsNetworkingActive()
#endif
        )
        {
            InputEventNotificationBus::MultiHandler::BusDisconnect();
            InputChannelEventListener::Disconnect();
            SetAddVelocityForTimestepVsTick(true);
            if (m_networkFPCObject != nullptr)
            {
#ifdef NETWORKFPC
                m_networkFPCControllerObject = static_cast<NetworkFPCController*>(m_networkFPCObject->GetController());
                NetworkFPCControllerRequestBus::BroadcastResult(m_networkFPCEnabled, &NetworkFPCControllerRequestBus::Events::GetEnabled);
#endif
            }
            if (m_networkFPCBotAnimationObject != nullptr)
            {
#ifdef NETWORKFPC
                m_networkFPCBotAnimationControllerObject =
                    static_cast<NetworkFPCBotAnimationController*>(m_networkFPCBotAnimationObject->GetController());
#endif
            }
        }
        else
        {
            // Check whether the game is being ran in the O3DE editor
            AZ::ApplicationTypeQuery applicationType;
            if (auto componentApplicationRequests = AZ::Interface<AZ::ComponentApplicationRequests>::Get();
                componentApplicationRequests != nullptr)
            {
                componentApplicationRequests->QueryApplicationType(applicationType);
            }

            // If not running in the editor and the timestep is less than or equal to 1/(refresh rate) then disable camera interpolation
            if (!applicationType.IsEditor() && !GetIsNetworkingActive())
            {
                AzFramework::NativeWindowHandle windowHandle = nullptr;
                windowHandle = AZ::RPI::ViewportContextRequests::Get()->GetDefaultViewportContext()->GetWindowHandle();
                if (windowHandle)
                {
                    decltype(AZStd::declval<AzFramework::WindowRequests>().GetDisplayRefreshRate()) refreshRate = 60;
                    AzFramework::WindowRequestBus::EventResult(
                        refreshRate, windowHandle, &AzFramework::WindowRequestBus::Events::GetDisplayRefreshRate);

                    const AzPhysics::SystemConfiguration* config = AZ::Interface<AzPhysics::SystemInterface>::Get()->GetConfiguration();

                    // Disable camera interpolation if the physics timestep is less than or equal to the refresh time
                    m_frameTime = 1.f / static_cast<float>(refreshRate);
                    if (config->m_fixedTimestep <= 1.f / static_cast<float>(refreshRate))
                        m_cameraInterpolation = false;
                }
            }
        }
    }

    void FirstPersonControllerComponent::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("PhysicsCharacterControllerService"));
        required.push_back(AZ_CRC_CE("PhysicsWorldBodyService"));
        required.push_back(AZ_CRC_CE("TransformService"));
    }

    void FirstPersonControllerComponent::GetDependentServices(AZ::ComponentDescriptor::DependencyArrayType& dependent)
    {
        dependent.push_back(AZ_CRC_CE("InputConfigurationService"));
    }

    void FirstPersonControllerComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("FirstPersonControllerService"));
        provided.push_back(AZ_CRC_CE("FirstPersonControllerComponent"));
    }

    void FirstPersonControllerComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("FirstPersonControllerService"));
        incompatible.push_back(AZ_CRC_CE("InputService"));
    }

    void FirstPersonControllerComponent::AssignConnectInputEvents()
    {
        // Disconnect prior to connecting since this may be a reassignment
        InputEventNotificationBus::MultiHandler::BusDisconnect();

        if (m_controlMap.size() != (sizeof(m_inputNames) / sizeof(AZStd::string*)))
        {
            AZ_Error("First Person Controller Component", false, "Number of input IDs not equal to number of input names!");
        }
        else
        {
            for (auto& it_event : m_controlMap)
            {
                *(it_event.first) = StartingPointInput::InputEventNotificationId(
                    (m_inputNames[std::distance(m_controlMap.begin(), m_controlMap.find(it_event.first))])->c_str());
                if (!m_networkFPCEnabled)
                    InputEventNotificationBus::MultiHandler::BusConnect(*(it_event.first));
            }
        }
    }

    void FirstPersonControllerComponent::OnPressed(float value)
    {
        const InputEventNotificationId* inputId = InputEventNotificationBus::GetCurrentBusId();
        if (inputId == nullptr)
            return;

        if (*inputId == m_rotateYawEventId)
        {
            m_yawValue += value;
            return;
        }
        else if (*inputId == m_rotatePitchEventId)
        {
            m_pitchValue += value;
            return;
        }
        else if (*inputId == m_sprintEventId)
        {
            m_sprintValue = value;
            if (m_sprintInAir || m_grounded || m_coyoteTimeNoGravityActive)
            {
                m_sprintEffectiveValue = value;
                m_sprintAccelValue = value * m_sprintAccelScale;
            }
            else
            {
                m_sprintEffectiveValue = 0.f;
                m_sprintAccelValue = 0.f;
            }
            return;
        }

        for (auto& it_event : m_controlMap)
        {
            if (*inputId == *(it_event.first) && !(*(it_event.first) == m_sprintEventId))
            {
                *(it_event.second) = value;
                return;
                // AZ_Printf("Pressed", it_event.first->ToString().c_str());
            }
        }
    }

    void FirstPersonControllerComponent::OnReleased(float value)
    {
        const InputEventNotificationId* inputId = InputEventNotificationBus::GetCurrentBusId();
        if (inputId == nullptr)
            return;

        if (*inputId == m_sprintEventId)
        {
            m_sprintEffectiveValue = 0.f;
            m_sprintAccelValue = 0.f;
            return;
        }

        for (auto& it_event : m_controlMap)
        {
            if (*inputId == *(it_event.first))
            {
                *(it_event.second) = value;
                return;
                // AZ_Printf("Released", it_event.first->ToString().c_str());
            }
        }
    }

    void FirstPersonControllerComponent::OnHeld(float value)
    {
        const InputEventNotificationId* inputId = InputEventNotificationBus::GetCurrentBusId();
        if (inputId == nullptr)
            return;

        if (*inputId == m_rotateYawEventId)
        {
            m_yawValue += value;
            return;
        }
        else if (*inputId == m_rotatePitchEventId)
        {
            m_pitchValue += value;
            return;
        }
        // Repeatedly update the sprint value since we are setting it to 1 under certain movement conditions
        else if (*inputId == m_sprintEventId)
        {
            m_sprintValue = value;

            const bool notRecentlyGrounded = AZStd::all_of(
                m_prevNTicksGrounded.begin(),
                m_prevNTicksGrounded.end(),
                [](bool gnd)
                {
                    return gnd == false;
                });
            const bool groundedRecently = !notRecentlyGrounded;

            if (m_grounded || m_coyoteTimeNoGravityActive || groundedRecently || m_sprintPrevValue == 0.f || m_sprintInAir)
            {
                m_sprintEffectiveValue = value;
                m_sprintAccelValue = value * m_sprintAccelScale;
            }
            else
            {
                m_sprintEffectiveValue = 0.f;
                m_sprintAccelValue = 0.f;
            }
        }
    }

    bool FirstPersonControllerComponent::OnInputChannelEventFiltered(const AzFramework::InputChannel& inputChannel)
    {
        const AzFramework::InputDeviceId& deviceId = inputChannel.GetInputDevice().GetInputDeviceId();

        // TODO: Implement gamepad support
        // AZ_Printf("First Person Controller Component", "OnInputChannelEventFiltered");
        if (AzFramework::InputDeviceGamepad::IsGamepadDevice(deviceId))
            OnGamepadEvent(inputChannel);

        return false;
    }

    void FirstPersonControllerComponent::OnGamepadEvent(const AzFramework::InputChannel& inputChannel)
    {
        // TODO: Implement gamepad support
        const AzFramework::InputChannelId& channelId = inputChannel.GetInputChannelId();

        if (channelId == AzFramework::InputDeviceGamepad::ThumbStickDirection::LR)
        {
            m_rightValue = inputChannel.GetValue();
            m_leftValue = 0.f;
        }
        else if (channelId == AzFramework::InputDeviceGamepad::ThumbStickDirection::LL)
        {
            m_rightValue = 0.f;
            m_leftValue = inputChannel.GetValue();
        }

        if (channelId == AzFramework::InputDeviceGamepad::ThumbStickDirection::LU)
        {
            m_forwardValue = inputChannel.GetValue();
            m_backValue = 0.f;
        }
        else if (channelId == AzFramework::InputDeviceGamepad::ThumbStickDirection::LD)
        {
            m_forwardValue = 0.f;
            m_backValue = inputChannel.GetValue();
        }

        if (channelId == AzFramework::InputDeviceGamepad::ThumbStickAxis1D::RX)
        {
            m_cameraRotationAnglesDelta.SetZ(-1.f * inputChannel.GetValue() * m_yawSensitivity);
            m_rotatingYawViaScriptGamepad = true;
        }

        if (channelId == AzFramework::InputDeviceGamepad::ThumbStickAxis1D::RY)
        {
            m_cameraRotationAnglesDelta.SetX(inputChannel.GetValue() * m_pitchSensitivity);
            m_rotatingPitchViaScriptGamepad = true;
        }
    }

    int FirstPersonControllerComponent::GetTickOrder()
    {
        return AZ::TICK_PRE_RENDER;
    }

    void FirstPersonControllerComponent::OnTick(float deltaTime, AZ::ScriptTimePoint)
    {
        ProcessInput(deltaTime, 0);
    }

    void FirstPersonControllerComponent::OnNetworkTickStart(const float deltaTime, const bool server, const AZ::EntityId& entityId)
    {
        if (!m_isAutonomousClient && !m_isServer && !m_isHost)
        {
#ifdef NETWORKFPC
            NetworkFPCControllerRequestBus::BroadcastResult(
                m_isServer, &NetworkFPCControllerRequestBus::Events::GetIsNetEntityRoleAuthority);
#endif
            if (!m_isServer)
            {
                NotAutonomousSoDisconnect();
                FirstPersonControllerComponentRequestBus::Handler::BusDisconnect(GetEntityId());
                return;
            }
        }
        if (entityId != GetEntityId())
            return;
        if (!((m_isHost && server) || (m_isServer && !server)))
        {
            FirstPersonControllerComponentNotificationBus::Broadcast(
                &FirstPersonControllerComponentNotificationBus::Events::OnNetworkFPCTickStart,
                (deltaTime * m_physicsTimestepScaleFactor),
                GetEntityId());
#ifdef NETWORKFPC
            if (!m_networkFPCEnabled)
                NetworkFPCControllerRequestBus::BroadcastResult(m_networkFPCEnabled, &NetworkFPCControllerRequestBus::Events::GetEnabled);
#endif
            ProcessInput(deltaTime, 2);
        }
    }

    void FirstPersonControllerComponent::OnNetworkTickFinish(const float deltaTime, const bool server, const AZ::EntityId& entityId)
    {
        if ((!m_isAutonomousClient && !m_isServer && !m_isHost && !m_isNetBot) || (entityId != GetEntityId()))
            return;
        if (!m_isServer)
            CaptureCharacterEyeTranslation();
        if (!((m_isHost && server) || (m_isServer && !server)))
            FirstPersonControllerComponentNotificationBus::Broadcast(
                &FirstPersonControllerComponentNotificationBus::Events::OnNetworkFPCTickFinish,
                (deltaTime * m_physicsTimestepScaleFactor),
                GetEntityId());
        m_prevNetworkFPCDeltaTime = deltaTime * m_physicsTimestepScaleFactor;
    }
    void FirstPersonControllerComponent::OnAutonomousClientActivated([[maybe_unused]] const AZ::EntityId& entityId)
    {
        FirstPersonControllerComponentNotificationBus::Broadcast(
            &FirstPersonControllerComponentNotificationBus::Events::OnNetworkFPCAutonomousClientActivated, entityId);
    }
    void FirstPersonControllerComponent::OnHostActivated([[maybe_unused]] const AZ::EntityId& entityId)
    {
        FirstPersonControllerComponentNotificationBus::Broadcast(
            &FirstPersonControllerComponentNotificationBus::Events::OnNetworkFPCHostActivated, entityId);
    }
    void FirstPersonControllerComponent::OnNonAutonomousClientActivated([[maybe_unused]] const AZ::EntityId& entityId)
    {
        FirstPersonControllerComponentNotificationBus::Broadcast(
            &FirstPersonControllerComponentNotificationBus::Events::OnNetworkFPCNonAutonomousClientActivated, entityId);
    }

    void FirstPersonControllerComponent::OnSceneSimulationStart(float physicsTimestep)
    {
        FirstPersonControllerComponentNotificationBus::Broadcast(
            &FirstPersonControllerComponentNotificationBus::Events::OnPhysicsTimestepStart,
            (physicsTimestep * m_physicsTimestepScaleFactor),
            GetEntityId());
        ProcessInput(physicsTimestep, 1);
    }

    void FirstPersonControllerComponent::OnSceneSimulationFinish(float physicsTimestep)
    {
        if (!m_networkFPCEnabled)
            CaptureCharacterEyeTranslation();
        FirstPersonControllerComponentNotificationBus::Broadcast(
            &FirstPersonControllerComponentNotificationBus::Events::OnPhysicsTimestepFinish,
            (physicsTimestep * m_physicsTimestepScaleFactor),
            GetEntityId());
        m_prevTimestep = physicsTimestep * m_physicsTimestepScaleFactor;
    }

    void FirstPersonControllerComponent::OnCameraAdded(const AZ::EntityId& cameraId)
    {
        if (!m_cameraEntityId.IsValid())
            m_cameraEntityId = cameraId;

        m_activeCameraEntity = GetEntityPtr(m_cameraEntityId);
        if (m_activeCameraEntity)
        {
            // Calculate initial eye height based on the difference between the camera and character.
            if (m_networkFPCObject == nullptr)
            {
                AZ::Vector3 characterWorldTranslation;
                AZ::TransformBus::EventResult(characterWorldTranslation, GetEntityId(), &AZ::TransformBus::Events::GetWorldTranslation);
                AZ::Vector3 cameraWorldTranslation;
                AZ::TransformBus::EventResult(cameraWorldTranslation, m_cameraEntityId, &AZ::TransformBus::Events::GetWorldTranslation);
                const AZ::Vector3 diff = cameraWorldTranslation - characterWorldTranslation;
                m_eyeHeight = diff.Dot(m_sphereCastsAxisDirectionPose.GetNormalized());
            }
            InitializeCameraTranslation();
            Camera::CameraRequestBus::Event(m_cameraEntityId, &Camera::CameraRequestBus::Events::MakeActiveView);
            // AZ_Printf("First Person Controller Component", "Camera entity %s activated and set as active view.",
            //     m_activeCameraEntity->GetName().empty() ? m_cameraEntityId.ToString().c_str() :
            //     m_activeCameraEntity->GetName().c_str());

            if (!IsCameraChildOfCharacter())
            {
                AZ::TransformInterface* characterTransform = GetEntity()->GetTransform();
                AZ::TransformInterface* cameraTransform = m_activeCameraEntity->GetTransform();
                cameraTransform->SetWorldRotation(AZ::Vector3(
                    cameraTransform->GetWorldRotation().GetX(),
                    cameraTransform->GetWorldRotation().GetY(),
                    characterTransform->GetWorldRotation().GetZ()));
                m_cameraYaw = cameraTransform->GetWorldRotation().GetZ();
            }
        }
        else
        {
            AZ_Warning(
                "FirstPersonControllerComponent",
                false,
                "Default camera ID %s from CameraNotificationBus is invalid.",
                cameraId.ToString().c_str());
            m_cameraEntityId = AZ::EntityId();
        }

        if (m_makeCameraChildOfCharacter && !IsCameraChildOfCharacter())
            AZ::TransformBus::Event(m_cameraEntityId, &AZ::TransformBus::Events::SetParent, GetEntityId());
    }

    AZ::Entity* FirstPersonControllerComponent::GetEntityPtr(const AZ::EntityId& entityId) const
    {
        auto ca = AZ::Interface<AZ::ComponentApplicationRequests>::Get();
        return ca ? ca->FindEntity(entityId) : nullptr;
    }

    void FirstPersonControllerComponent::InitializeCameraTranslation()
    {
        if (!m_activeCameraEntity || (m_networkFPCEnabled && m_isServer))
            return;

        // Set target translation for interpolation
        AZ::Vector3 characterWorldTranslation;
        AZ::TransformBus::EventResult(characterWorldTranslation, GetEntityId(), &AZ::TransformBus::Events::GetWorldTranslation);
        m_currentCharacterEyeTranslation =
            characterWorldTranslation + m_sphereCastsAxisDirectionPose * (m_eyeHeight + m_cameraLocalZTravelDistance);
        if (!m_cameraInterpolationXYOffset.IsZero())
            m_currentCharacterEyeTranslation +=
                AZ::Vector3(AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(AZ::Vector3(m_cameraInterpolationXYOffset)));
        m_prevCharacterEyeTranslation = m_currentCharacterEyeTranslation;

        // Set initial world translation for interpolation
        if (m_addVelocityForTimestepVsTick && m_cameraInterpolation)
        {
            AZ::TransformBus::Event(m_cameraEntityId, &AZ::TransformBus::Events::SetWorldTranslation, m_currentCharacterEyeTranslation);
            m_cameraTranslationOverwritten = true;
        }
    }

    void FirstPersonControllerComponent::LerpCameraToCharacter(const float deltaTime)
    {
        if (m_isServer || m_isNetBot)
            return;

        const bool networkFPCCameraInterpolationDisabled = !m_cameraInterpolation;
        if (m_networkFPCEnabled && networkFPCCameraInterpolationDisabled && m_networkFPCKeepCameraAtCharacter)
        {
            m_cameraInterpolation = !m_cameraInterpolation;
            CaptureCharacterEyeTranslation();
        }

        if (!m_activeCameraEntity || !m_addVelocityForTimestepVsTick || !m_cameraInterpolation ||
            (m_networkFPCEnabled && !m_networkFPCKeepCameraAtCharacter))
            return;

        // Update time accumulator
        m_cameraInterpolationTimeAccumulator += deltaTime;

        // Calculate interpolation factor
        float alpha;
        if (!m_networkFPCEnabled)
            alpha = AZ::GetMin(m_cameraInterpolationTimeAccumulator / m_prevTimestep, 1.f);
        else if (m_networkFPCEnabled && networkFPCCameraInterpolationDisabled && m_networkFPCKeepCameraAtCharacter)
        {
            // Skip the interpolation when it's disabled with NetworkFPC
            alpha = 1.f;
            m_cameraInterpolation = !m_cameraInterpolation;
        }
        else
            alpha = AZ::GetMin(m_cameraInterpolationTimeAccumulator / m_prevNetworkFPCDeltaTime, 1.f);

        // Interpolate translation
        const AZ::Vector3 interpolatedCameraTranslation = m_prevCharacterEyeTranslation.Lerp(m_currentCharacterEyeTranslation, alpha);
        AZ::TransformBus::Event(m_cameraEntityId, &AZ::TransformBus::Events::SetWorldTranslation, interpolatedCameraTranslation);
        m_cameraTranslationOverwritten = true;
    }

    // Helper function to check if camera is a child of the character
    bool FirstPersonControllerComponent::IsCameraChildOfCharacter()
    {
        if (!m_obtainedChildIds)
        {
            AZ::TransformBus::EventResult(m_children, GetEntityId(), &AZ::TransformBus::Events::GetChildren);
            m_obtainedChildIds = true;
        }

        for (const AZ::EntityId& childId : m_children)
            if (childId == m_cameraEntityId)
                return true;

        return false;
    }

    void FirstPersonControllerComponent::ResetCameraToCharacter()
    {
        if (m_isServer || m_isNetBot)
            return;
        // Set the translation of the camera to where the character is on each physics timestep
        if (m_addVelocityForTimestepVsTick && m_cameraInterpolation && m_activeCameraEntity &&
            (!m_networkFPCEnabled || m_networkFPCKeepCameraAtCharacter))
        {
            AZ::TransformBus::Event(m_cameraEntityId, &AZ::TransformBus::Events::SetWorldTranslation, m_currentCharacterEyeTranslation);
            m_cameraTranslationOverwritten = true;
        }
    }

    void FirstPersonControllerComponent::CaptureCharacterEyeTranslation()
    {
        if (m_addVelocityForTimestepVsTick && m_cameraInterpolation)
        {
            // Capture character's translation after each physics simulation step.
            m_prevCharacterEyeTranslation = m_currentCharacterEyeTranslation;
            AZ::TransformBus::EventResult(m_currentCharacterEyeTranslation, GetEntityId(), &AZ::TransformBus::Events::GetWorldTranslation);
            const AZ::Vector3 characterUpDirection =
                GetEntity()->GetTransform()->GetWorldRotationQuaternion().TransformVector(AZ::Vector3::CreateAxisZ());
            if (!IsCameraChildOfCharacter() && !characterUpDirection.IsClose(m_sphereCastsAxisDirectionPose))
                SetSphereCastsAxisDirectionPose(characterUpDirection);
            m_currentCharacterEyeTranslation += m_sphereCastsAxisDirectionPose * (m_eyeHeight + m_cameraLocalZTravelDistance);
            if (!m_cameraInterpolationXYOffset.IsZero())
                m_currentCharacterEyeTranslation += AZ::Vector3(
                    AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(AZ::Vector3(m_cameraInterpolationXYOffset)));
            m_cameraInterpolationTimeAccumulator = 0.f;
        }
    }

    void FirstPersonControllerComponent::SmoothRotation()
    {
        // Multiply by -1 since moving the mouse to the right produces a positive value
        // but a positive rotation about Z is counterclockwise
        if (!m_rotatingYawViaScriptGamepad)
            m_cameraRotationAnglesDelta.SetZ(-1.f * m_yawValue * m_yawSensitivity);
        else
        {
            m_rotatingYawViaScriptGamepad = false;
            if (m_updateCharacterAndCameraYawConsidersInput)
                m_cameraRotationAnglesDelta.SetZ(m_cameraRotationAnglesDelta.GetZ() - m_yawValue * m_yawSensitivity);
        }

        // Multiply by -1 since moving the mouse up produces a negative value from the input bus
        if (!m_rotatingPitchViaScriptGamepad)
            m_cameraRotationAnglesDelta.SetX(-1.f * m_pitchValue * m_pitchSensitivity);
        else
        {
            m_rotatingPitchViaScriptGamepad = false;
            if (m_updateCameraPitchConsidersInput)
                m_cameraRotationAnglesDelta.SetX(m_cameraRotationAnglesDelta.GetX() - m_pitchValue * m_pitchSensitivity);
        }

        // Set the yaw and pitch value back to zero since their aggregated value has been used
        m_yawValue = m_pitchValue = 0.f;

        const AZ::Quaternion targetLookRotationDelta = AZ::Quaternion::CreateFromEulerRadiansXYZ(m_cameraRotationAnglesDelta);

        m_cameraRotationAnglesDelta.SetZ(0.f);
        m_cameraRotationAnglesDelta.SetX(0.f);

        if (m_rotationDamp * 0.01f <= 1.f)
            m_lookRotationDelta = m_lookRotationDelta.Slerp(targetLookRotationDelta, m_rotationDamp * 0.01f);
        else
            m_lookRotationDelta = targetLookRotationDelta;
    }

    void FirstPersonControllerComponent::UpdateRotation(const float deltaTime, const AZ::u8 tickTimestepNetwork)
    {
        if (!m_enableCameraCharacterRotation || (m_networkFPCEnabled && m_isServer && tickTimestepNetwork == 0))
            return;

        SmoothRotation();
        AZ::Vector3 lookRotationDelta = m_lookRotationDelta.GetEulerRadians();

        // Get the character's transform
        AZ::TransformInterface* characterTransform = GetEntity()->GetTransform();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            characterTransform = m_networkFPCControllerObject->GetEntity()->GetTransform();
        if (m_networkFPCEnabled)
            m_yawValue = 0.f;
#endif

        if (!m_networkFPCEnabled || tickTimestepNetwork == 2)
        {
            // Get the current heading
            if (tickTimestepNetwork == 2 && !m_scriptSetCurrentHeadingTick)
                m_currentHeading = characterTransform->GetWorldRotation().GetZ();

            // Apply the yaw to the character
            if (tickTimestepNetwork != 2 && !m_scriptSetCurrentHeadingTick)
                characterTransform->RotateAroundLocalZ(lookRotationDelta.GetZ());
            else if (m_scriptSetCurrentHeadingTick)
                characterTransform->SetLocalRotation(AZ::Vector3(
                    characterTransform->GetLocalRotation().GetX(), characterTransform->GetLocalRotation().GetY(), m_currentHeading));

            // Retain the look rotation delta in NetworkFPC, to be retrieved on next frame tick
            if (tickTimestepNetwork == 2 && m_networkFPCControllerObject != nullptr)
            {
                m_networkFPCRotationSliceAccumulator = 0.f;
                if (!m_networkFPCCameraAligned)
                {
                    m_cameraYaw = m_currentHeading;
                    m_networkFPCCameraAligned = true;
                }
#ifdef NETWORKFPC
                m_networkFPCControllerObject->SetYawDeltaOvershoot(0.f);
                m_networkFPCControllerObject->SetPitchDeltaOvershoot(0.f);
#endif
            }

            // Done applying rotations to the character for multiplayer, camera rotations will be applied on frame ticks
            if (tickTimestepNetwork == 2 && !m_isServer)
            {
#ifdef NETWORKFPC
                if (m_performedRotationOnTick)
                    m_cumulativeLookRotationDelta =
                        m_residualLookRotationDelta + m_networkFPCControllerObject->GetLookRotationDelta().GetEulerRadians();
                else
                    m_cumulativeLookRotationDelta += m_networkFPCControllerObject->GetLookRotationDelta().GetEulerRadians();
#endif
                m_residualLookRotationDelta = m_cumulativeLookRotationDelta;
                m_performedRotationOnTick = false;
                return;
            }
        }
        else if (m_networkFPCControllerObject != nullptr)
        {
            // Perform the camera rotation by slicing the change that has been accumulated to the character's heading
            m_performedRotationOnTick = true;
            const float slice = AZ::GetMax(m_prevNetworkFPCDeltaTime / deltaTime, 1.f);
            m_networkFPCRotationSliceAccumulator += 1.f / slice;
#ifdef NETWORKFPC
            lookRotationDelta = m_cumulativeLookRotationDelta / slice;
            // Account for the camera rotation undershooting
            m_residualLookRotationDelta -= lookRotationDelta;
            // Compensate the character's yaw from the camera overshooting due to timing jitter
            if (m_networkFPCRotationSliceAccumulator > 1.f)
            {
                m_networkFPCControllerObject->SetYawDeltaOvershoot((m_cameraYaw + lookRotationDelta.GetZ()) - m_currentHeading);
                m_networkFPCControllerObject->SetPitchDeltaOvershoot(
                    m_cumulativeLookRotationDelta.GetX() * (m_networkFPCRotationSliceAccumulator - 1.f));
                m_residualLookRotationDelta = AZ::Vector3::CreateZero();
            }
#endif
        }

        if (m_activeCameraEntity)
        {
            m_cameraRotationTransform = m_activeCameraEntity->GetTransform();

            if (IsCameraChildOfCharacter())
            {
                // Apply pitch to camera's local rotation, yaw follows the parent character entity
                m_cameraRotationTransform->SetLocalRotation(AZ::Vector3(
                    AZ::GetClamp(
                        m_cameraRotationTransform->GetLocalRotation().GetX() + lookRotationDelta.GetX(),
                        m_cameraPitchMinAngle,
                        m_cameraPitchMaxAngle),
                    m_cameraRotationTransform->GetLocalRotation().GetY(),
                    m_cameraRotationTransform->GetLocalRotation().GetZ()));
                m_cameraYaw = m_cameraRotationTransform->GetLocalRotation().GetZ();
                m_cameraPitch = m_cameraRotationTransform->GetLocalRotation().GetX();
            }
            else if (
                m_addVelocityForTimestepVsTick &&
                ((!m_networkFPCEnabled && m_cameraInterpolation) || (m_networkFPCEnabled && m_networkFPCKeepCameraAtCharacter)))
            {
                // Follow the character's rotation and apply a delta to the pitch
                m_cameraYaw += lookRotationDelta.GetZ();

                const float characterPitch = characterTransform->GetLocalRotation().GetX();
                const float pitchDelta = lookRotationDelta.GetX() + (characterPitch - m_prevCharacterPitch);
                float angleFromZ = AZ::Vector3::CreateAxisZ().Angle(
                    AZ::Vector3(0.f, m_sphereCastsAxisDirectionPose.GetY(), m_sphereCastsAxisDirectionPose.GetZ()));
                if (m_sphereCastsAxisDirectionPose.GetY() < 0.f)
                    angleFromZ *= -1.f;
                m_prevCharacterPitch = characterPitch;
                m_cameraPitch =
                    AZ::GetClamp(m_cameraPitch + pitchDelta, m_cameraPitchMinAngle - angleFromZ, m_cameraPitchMaxAngle - angleFromZ);

                const float characterRoll = characterTransform->GetLocalRotation().GetY();
                const float rollDelta = (characterRoll - m_prevCharacterRoll);
                m_prevCharacterRoll = characterRoll;
                m_cameraRoll += rollDelta;

                const AZ::Quaternion yawRotation = AZ::Quaternion::CreateFromAxisAngle(m_sphereCastsAxisDirectionPose, m_cameraYaw);
                AZ::Quaternion pitchRotation;
                AZ::Quaternion rollRotation;
                if (m_sphereCastsAxisDirectionPose == AZ::Vector3::CreateAxisZ() || m_sphereCastsAxisDirectionPose.GetZ() < 0.f)
                {
                    pitchRotation = AZ::Quaternion::CreateRotationX(m_cameraPitch);
                    rollRotation = AZ::Quaternion::CreateRotationY(m_cameraRoll);
                }
                else
                {
                    // Strip out the yaw and use the character's local X and Y axes for the camera's pitch and roll
                    const AZ::Quaternion characterRotation = GetEntity()->GetTransform()->GetWorldRotationQuaternion();
                    const AZ::Vector3 forward = characterRotation.TransformVector(AZ::Vector3::CreateAxisX());
                    const float yawAngle = atan2(forward.GetY(), forward.GetX());
                    const AZ::Quaternion characterRotationWithoutYaw =
                        characterRotation * AZ::Quaternion::CreateRotationZ(yawAngle).GetConjugate();
                    pitchRotation = AZ::Quaternion::CreateFromAxisAngle(
                        characterRotationWithoutYaw.TransformVector(AZ::Vector3::CreateAxisX()), m_cameraPitch);
                    rollRotation = AZ::Quaternion::CreateFromAxisAngle(
                        characterRotationWithoutYaw.TransformVector(AZ::Vector3::CreateAxisY()), m_cameraRoll);
                }
#ifdef NETWORKFPC
                if (GetIsNetworkingActive() && !m_isNetBot && !m_isServer)
#endif
                {
                    m_cameraRotationTransform->SetLocalRotationQuaternion(yawRotation * pitchRotation * rollRotation);
                    m_cameraRotationOverwritten = true;
                }
            }
            else
            {
                // Update yaw and pitch for camera's local rotation
                m_cameraYaw += lookRotationDelta.GetZ();
                const AZ::Quaternion yawRotation = AZ::Quaternion::CreateRotationZ(m_cameraYaw);
                m_cameraPitch = AZ::GetClamp(m_cameraPitch + lookRotationDelta.GetX(), m_cameraPitchMinAngle, m_cameraPitchMaxAngle);
                const AZ::Quaternion pitchRotation = AZ::Quaternion::CreateRotationX(m_cameraPitch);

#ifdef NETWORKFPC
                if (GetIsNetworkingActive() && !m_isNetBot && !m_isServer && m_networkFPCKeepCameraAtCharacter)
#else
                if (IsCameraChildOfCharacter() || m_cameraInterpolation)
#endif
                {
                    m_cameraRotationTransform->SetLocalRotationQuaternion(yawRotation * pitchRotation);
                    m_cameraRotationOverwritten = true;
                }
            }
        }

#ifdef NETWORKFPC
        if (m_networkFPCEnabled)
            m_pitchValue = 0.f;
#endif

        // Update heading and pitch
        if (!m_scriptSetCurrentHeadingTick)
            m_currentHeading = characterTransform->GetWorldRotation().GetZ();
        else
            m_scriptSetCurrentHeadingTick = false;
    }

    // Here input target velocity is with respect to the character's frame of reference when m_instantVelocityRotation == true
    // and it's with respect to the world when m_instantVelocityRotation == false
    AZ::Vector2 FirstPersonControllerComponent::LerpVelocityXY(const AZ::Vector2& inputTargetVelocityXY, const float deltaTime)
    {
        m_totalLerpTime = m_prevApplyVelocityXY.GetDistance(inputTargetVelocityXY) / m_accel;

        if (m_totalLerpTime == 0.f)
        {
            m_accelerating = false;
            m_decelerationFactorApplied = false;
            m_opposingDecelFactorApplied = false;
            return m_prevApplyVelocityXY;
        }

        // Apply the sprint factor to the acceleration (dt) based on the sprint having been (recently) pressed
        const float lastLerpTime = m_lerpTime;

        float lerpDeltaTime =
            (m_sprintAccumulatedAccel > 0.f || m_sprintVelocityAdjust != 1.f) ? deltaTime * m_sprintAccelAdjust : deltaTime;
        if (m_sprintAccelValue < 1.f && m_sprintAccumulatedAccel > 0.f)
            lerpDeltaTime = deltaTime * m_sprintAccelAdjust;

        lerpDeltaTime *= m_grounded ? 1.f : m_jumpAccelFactor;

        lerpDeltaTime *= m_crouching ? m_crouchAccelScale : 1.f;

        m_lerpTime += lerpDeltaTime;

        if (m_lerpTime >= m_totalLerpTime)
            m_lerpTime = m_totalLerpTime;

        // Lerp the velocity from the last applied velocity to the input target velocity
        AZ::Vector2 newVelocityXY = m_prevApplyVelocityXY.Lerp(inputTargetVelocityXY, m_lerpTime / m_totalLerpTime);

        // Decelerate at a different rate than the acceleration
        if (newVelocityXY.GetLength() < m_applyVelocityXY.GetLength())
        {
            m_accelerating = false;
            m_decelerationFactorApplied = true;
            // Get the current velocity vector with respect to the character's local coordinate system
            const AZ::Vector2 applyVelocityHeading =
                AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(AZ::Vector3(m_applyVelocityXY)));

            // Compare the direction of the current velocity vector against the desired direction
            // and if it's greater than 90 degrees then decelerate even more
            if (inputTargetVelocityXY.GetLength() != 0.f && m_instantVelocityRotation
                    ? (abs(applyVelocityHeading.AngleSafe(inputTargetVelocityXY)) > AZ::Constants::HalfPi)
                    : (abs(m_applyVelocityXY.AngleSafe(inputTargetVelocityXY)) > AZ::Constants::HalfPi))
            {
                m_opposingDecelFactorApplied = true;
                m_decelerationFactorApplied = false;
                // Compute the deceleration factor based on the magnitude of the input target velocity
                float greatestScale = m_forwardScale;
                for (float scale : { m_forwardScale, m_backScale, m_leftScale, m_rightScale })
                    if (greatestScale < abs(scale))
                        greatestScale = abs(scale);

                AZ::Vector2 inputTargetVelocityXYLocal = inputTargetVelocityXY;
                if (!m_instantVelocityRotation)
                    inputTargetVelocityXYLocal =
                        AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(AZ::Vector3(inputTargetVelocityXY)));

                if (m_standing || m_sprintWhileCrouched)
                    m_decelerationFactor =
                        (m_decel +
                         (m_opposingDecel - m_decel) * inputTargetVelocityXYLocal.GetLength() /
                             (m_speed * (1.f + (m_sprintVelocityAdjust - 1.f)) * greatestScale));
                else
                    m_decelerationFactor =
                        (m_decel +
                         (m_opposingDecel - m_decel) * inputTargetVelocityXYLocal.GetLength() / (m_speed * m_crouchScale * greatestScale));
            }
            else
            {
                m_decelerationFactor = m_decel;
                m_opposingDecelFactorApplied = false;
            }

            // Use the deceleration factor to get the lerp time closer to the total lerp time at a faster rate
            m_lerpTime = lastLerpTime + lerpDeltaTime * m_decelerationFactor;

            if (m_lerpTime >= m_totalLerpTime)
                m_lerpTime = m_totalLerpTime;

            // Compensate for possible translation overshoot when the target velocity is zero
            float deltaTimeRatio = 1.0f;
            if (m_lerpTime != m_totalLerpTime && inputTargetVelocityXY.IsZero() &&
                (m_lerpTime + lerpDeltaTime * m_decelerationFactor) > m_totalLerpTime)
                deltaTimeRatio = (lerpDeltaTime - ((m_lerpTime + lerpDeltaTime * m_decelerationFactor) - m_totalLerpTime)) / lerpDeltaTime;

            AZ::Vector2 newVelocityXYDecel =
                m_prevApplyVelocityXY.Lerp(inputTargetVelocityXY, m_lerpTime / m_totalLerpTime) * deltaTimeRatio;
            if (newVelocityXYDecel.GetLength() < m_applyVelocityXY.GetLength())
                newVelocityXY = newVelocityXYDecel;
        }
        else
        {
            m_accelerating = true;
            m_decelerationFactorApplied = false;
            m_opposingDecelFactorApplied = false;
        }

        if (!AZ::IsClose(m_sprintAccelAdjust, 1.f))
        {
            if (!AZ::IsClose(m_sprintVelocityAdjust, 1.f) || (newVelocityXY.GetLength() < m_applyVelocityXY.GetLength()))
                m_sprintAccumulatedAccel += (newVelocityXY.GetLength() - m_applyVelocityXY.GetLength());
            else
                m_sprintAccumulatedAccel = 0.f;

            if (m_sprintAccumulatedAccel < 0.f)
                m_sprintAccumulatedAccel = 0.f;
        }
        else
            m_sprintAccumulatedAccel = 0.f;

        if (m_applyVelocityXY == AZ::Vector2::CreateZero())
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnStartedMoving);

        if (newVelocityXY == inputTargetVelocityXY)
        {
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnTargetVelocityReached);

            const bool vXCrossYPos = (m_velocityXCrossYDirection.GetZ() >= 0.f);
            if (newVelocityXY.GetLength() == 0.f)
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnStopped);
            else if (
                vXCrossYPos &&
                (AZ::IsClose(
                    newVelocityXY.GetLength(),
                    m_speed *
                        CreateEllipseScaledVector(newVelocityXY.GetNormalized(), m_forwardScale, m_backScale, m_leftScale, m_rightScale)
                            .GetLength())))
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnTopWalkSpeedReached);
            else if (
                !vXCrossYPos &&
                (AZ::IsClose(
                    newVelocityXY.GetLength(),
                    m_speed *
                        CreateEllipseScaledVector((-newVelocityXY).GetNormalized(), m_forwardScale, m_backScale, m_leftScale, m_rightScale)
                            .GetLength())))
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnTopWalkSpeedReached);
            else if (
                vXCrossYPos &&
                (AZ::IsClose(
                    newVelocityXY.GetLength(),
                    m_speed *
                        CreateEllipseScaledVector(
                            newVelocityXY.GetNormalized(),
                            m_sprintScaleForward * m_forwardScale,
                            m_sprintScaleBack * m_backScale,
                            m_sprintScaleLeft * m_leftScale,
                            m_sprintScaleRight * m_rightScale)
                            .GetLength())))
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnTopSprintSpeedReached);
            else if (
                !vXCrossYPos &&
                (AZ::IsClose(
                    newVelocityXY.GetLength(),
                    m_speed *
                        CreateEllipseScaledVector(
                            (-newVelocityXY).GetNormalized(),
                            m_sprintScaleForward * m_forwardScale,
                            m_sprintScaleBack * m_backScale,
                            m_sprintScaleLeft * m_leftScale,
                            m_sprintScaleRight * m_rightScale)
                            .GetLength())))
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnTopSprintSpeedReached);
        }

        return newVelocityXY;
    }

    AZ::Vector2 FirstPersonControllerComponent::CreateEllipseScaledVector(
        const AZ::Vector2& unscaledVector, float forwardScale, float backScale, float leftScale, float rightScale)
    {
        if (unscaledVector.IsZero())
            return AZ::Vector2::CreateZero();

        const float x = unscaledVector.GetX();
        const float y = unscaledVector.GetY();
        const float length = unscaledVector.GetLength();

        // Select the ellipse radii based on the quadrant
        const float xScale = (x >= 0.f) ? rightScale : leftScale;
        const float yScale = (y >= 0.f) ? forwardScale : backScale;

        // Ellipse intersection
        const float denominatorSquared = (yScale * x) * (yScale * x) + (xScale * y) * (xScale * y);

        // Prevent division by zero if the scales are zero
        if (denominatorSquared <= 0.f)
            return AZ::Vector2::CreateZero();

        // Compute the scaling factor
        const float scale = (xScale * yScale * length) / sqrt(denominatorSquared);

        // Apply the scaling
        return AZ::Vector2(scale * x, scale * y);
    }

    void FirstPersonControllerComponent::ApplyMovingUpInclineXYSpeedFactor()
    {
        if (!m_velocityXCrossYTracksNormal || !m_movingUpInclineSlowed || m_targetVelocity.IsZero())
            return;

        if (m_grounded)
        {
            // In case the character is moving down an incline, set m_movingUpInclineFactor to 1
            m_movingUpInclineFactor = 1.f;

            // The character is not on an incline, so don't apply an incline factor
            if (m_velocityXCrossYDirection.IsClose(m_velocityZPosDirection))
            {
                m_groundCloseSumNormals = m_velocityZPosDirection;
                return;
            }

            if (AZ::Vector3(m_targetVelocity.GetX(), m_targetVelocity.GetY(), 0.f).Angle(m_velocityXCrossYDirection) >
                AZ::Constants::HalfPi)
            {
                m_groundCloseSumNormals = m_velocityXCrossYDirection;

                // Calculate the steepness of the incline
                const float steepness = m_velocityZPosDirection.Angle(m_velocityXCrossYDirection) / AZ::Constants::HalfPi;

                // Get the component of the velocity vector pointing towards the incline
                const AZ::Vector2 normalizedVectorTowardsIncline = AZ::Vector2(-m_velocityXCrossYDirection).GetNormalized();
                const AZ::Vector2 currentVelocityXYTowardsIncline =
                    AZ::Vector2(m_targetVelocity).GetProjected(normalizedVectorTowardsIncline);

                // Calculate the maximum expected velocity when moving directly towards the incline
                AZ::Vector2 maxVelocityXYTowardsIncline = m_targetVelocity.GetLength() * normalizedVectorTowardsIncline;
                const AZ::Vector3 tiltedMaxVelocityXYTowardsIncline =
                    TiltVectorXCrossY(maxVelocityXYTowardsIncline, m_velocityXCrossYDirection);
                maxVelocityXYTowardsIncline = AZ::Vector2(tiltedMaxVelocityXYTowardsIncline);

                // Use the steepness and ratio of the velocity towards the incline and the max velocity towards the incline as the factor
                const float currentSpeedTowardsIncline = currentVelocityXYTowardsIncline.GetLength();
                const float maxSpeedTowardsIncline = maxVelocityXYTowardsIncline.GetLength();
                if (currentSpeedTowardsIncline != 0.f && maxSpeedTowardsIncline != 0.f)
                    m_movingUpInclineFactor = AZStd::min(
                        (1.f - steepness * currentSpeedTowardsIncline / maxSpeedTowardsIncline),
                        (1.f - steepness) * maxSpeedTowardsIncline / currentSpeedTowardsIncline);

                m_targetVelocity *= m_movingUpInclineFactor;
                m_nextLikelyTargetVelocity *= m_movingUpInclineFactor;
            }
            // Putting else here would be explicitly moving down an incline
        }
        else if (!m_instantVelocityRotation)
        {
            const AZ::Vector3 groundCloseSumNormals = GetGroundCloseSumNormalsDirection();

            // An incline isn't below the character, so don't apply an incline factor
            if (groundCloseSumNormals.IsZero() && m_movingUpInclineFactor == 1.f)
                return;
            else if (!groundCloseSumNormals.IsZero())
                m_groundCloseSumNormals = groundCloseSumNormals;
            else if (m_airTime < m_coyoteTime && !m_ungroundedDueToJump && m_coyoteTimeTracksLastNormal)
                m_groundCloseSumNormals = m_coyoteVelocityXCrossYDirection;
            else if (!m_ungroundedDueToJump && !m_coyoteTimeTracksLastNormal)
                m_groundCloseSumNormals = m_velocityZPosDirection;

            if (AZ::Vector3(m_targetVelocity.GetX(), m_targetVelocity.GetY(), 0.f).Angle(m_groundCloseSumNormals) > AZ::Constants::HalfPi)
            {
                // Calculate the steepness of the incline
                const float steepness = m_velocityZPosDirection.Angle(m_groundCloseSumNormals) / AZ::Constants::HalfPi;

                // Get the velocity that would be tilted if the character were grounded
                const AZ::Vector2 velocityXYTilted = AZ::Vector2(TiltVectorXCrossY(m_inputTargetVelocityXY, m_groundCloseSumNormals));

                // Get the component of the velocity vector pointing towards the incline
                const AZ::Vector2 prevNormalizedVectorTowardsIncline = AZ::Vector2(-m_groundCloseSumNormals).GetNormalized();
                const AZ::Vector2 currentVelocityXYTowardsIncline =
                    AZ::Vector2(velocityXYTilted).GetProjected(prevNormalizedVectorTowardsIncline);

                // Calculate the maximum expected velocity when moving directly towards the incline
                AZ::Vector2 maxVelocityXYTowardsIncline = m_inputTargetVelocityXY.GetLength() * prevNormalizedVectorTowardsIncline;
                const AZ::Vector3 tiltedMaxVelocityXYTowardsIncline =
                    TiltVectorXCrossY(maxVelocityXYTowardsIncline, m_groundCloseSumNormals);
                maxVelocityXYTowardsIncline = AZ::Vector2(tiltedMaxVelocityXYTowardsIncline);

                // Use the steepness and ratio of the velocity towards the incline and the max velocity towards the incline as the factor
                const float currentSpeedTowardsIncline = currentVelocityXYTowardsIncline.GetLength();
                const float maxSpeedTowardsIncline = maxVelocityXYTowardsIncline.GetLength();
                if (currentSpeedTowardsIncline != 0.f && maxSpeedTowardsIncline != 0.f)
                    m_movingUpInclineFactor = AZStd::min(
                        (1.f - steepness * currentSpeedTowardsIncline / maxSpeedTowardsIncline),
                        (1.f - steepness) * maxSpeedTowardsIncline / currentSpeedTowardsIncline);

                if (!(m_airTime < m_coyoteTime && !m_ungroundedDueToJump))
                {
                    m_targetVelocity.SetX(velocityXYTilted.GetX() * m_movingUpInclineFactor);
                    m_targetVelocity.SetY(velocityXYTilted.GetY() * m_movingUpInclineFactor);
                    m_nextLikelyTargetVelocity.SetX(velocityXYTilted.GetX() * m_movingUpInclineFactor);
                    m_nextLikelyTargetVelocity.SetY(velocityXYTilted.GetY() * m_movingUpInclineFactor);
                }
                else
                {
                    m_targetVelocity *= m_movingUpInclineFactor;
                    m_nextLikelyTargetVelocity *= m_movingUpInclineFactor;
                }
            }
        }
        else
            m_movingUpInclineFactor = 1.f;
    }

    // Here input target velocity is with respect to the character's frame of reference
    void FirstPersonControllerComponent::SprintManager(const AZ::Vector2& inputTargetVelocityXY, const float deltaTime)
    {
        // Handle toggling the sprint key when it's enabled
        if (!m_sprintEnableToggle)
            m_sprintInputEngaged = m_sprintEffectiveValue != 0.f ? true : false;
        else if (m_sprintEnableToggle && !m_sprintInputEngaged && !m_sprintPrevValue && m_sprintEffectiveValue && !m_sprintAutoToggleQueued)
            m_sprintInputEngaged = true;
        else if (m_sprintEnableToggle && m_sprintInputEngaged && !m_sprintPrevValue && m_sprintEffectiveValue)
            m_sprintInputEngaged = false;
        else if (m_sprintAutoToggleQueued && !m_sprintInputEngaged && !m_sprintPrevValue && m_sprintEffectiveValue)
            m_sprintAutoToggleQueued = false;

        // The sprint value should never be 0, it shouldn't be applied if you're trying to moving backwards,
        // and it shouldn't be applied if you're crouching (depending on various settings)
        if ((!m_sprintWhileCrouched && !m_crouchSprintCausesStanding && !m_standing) || m_applyVelocityXY.IsZero() ||
            (m_forwardValue == -m_backValue && -m_leftValue == m_rightValue) || (inputTargetVelocityXY.IsZero()) ||
            (m_sprintInputEngaged && !m_sprintBackwards &&
             ((!m_forwardValue && !m_leftValue && !m_rightValue) || (!m_forwardValue && -m_leftValue == m_rightValue) ||
              (inputTargetVelocityXY.GetY() < 0.f))))
        {
            if (m_sprintEnableToggle && m_sprintToggleAutomatically && m_sprintInputEngaged)
                m_sprintAutoToggleQueued = true;

            m_sprintInputEngaged = false;
        }
        else if (m_sprintAutoToggleQueued)
        {
            m_sprintInputEngaged = true;
            m_sprintAutoToggleQueued = false;
        }

        if (m_sprintEnableToggle && m_sprintInputEngaged)
            m_sprintAccelValue = m_sprintAccelScale;
        else if (m_sprintEnableToggle && !m_sprintInputEngaged)
            m_sprintAccelValue = 0.f;

        if ((m_sprintViaScript && m_sprintEnableDisable) &&
            (inputTargetVelocityXY.GetY() > 0.f || (inputTargetVelocityXY.GetY() == 0.f && inputTargetVelocityXY.GetX() != 0.f) ||
             m_sprintBackwards))
        {
            m_sprintInputEngaged = true;
            m_sprintAccelValue = m_sprintAccelScale;
        }
        else if (m_sprintViaScript && !m_sprintEnableDisable)
            m_sprintInputEngaged = false;

        // Reset the counter if there is no movement
        if (m_applyVelocityXY.IsZero())
            m_sprintAccumulatedAccel = 0.f;

        if (!m_sprintInputEngaged || m_sprintCooldownTimer != 0.f)
            m_sprintVelocityAdjust = 1.f;
        else
        {
            if (m_velocityXCrossYDirection.GetZ() >= 0.f)
                m_sprintVelocityAdjust = CreateEllipseScaledVector(
                                             inputTargetVelocityXY.GetNormalized(),
                                             m_sprintScaleForward,
                                             m_sprintScaleBack,
                                             m_sprintScaleLeft,
                                             m_sprintScaleRight)
                                             .GetLength();
            else
                m_sprintVelocityAdjust = CreateEllipseScaledVector(
                                             (-inputTargetVelocityXY).GetNormalized(),
                                             m_sprintScaleForward,
                                             m_sprintScaleBack,
                                             m_sprintScaleLeft,
                                             m_sprintScaleRight)
                                             .GetLength();
        }

        if (m_sprintPrevValue == 0.f && !AZ::IsClose(m_sprintVelocityAdjust, 1.f) && m_sprintHeldDuration < m_sprintMaxTime &&
            m_sprintCooldownTimer == 0.f)
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnSprintStarted);
        else if (m_sprintPrevValue == 1.f && !m_sprintInputEngaged && AZ::IsClose(m_sprintVelocityAdjust, 1.f))
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnSprintStopped);

        m_sprintPrevValue = m_sprintEffectiveValue;

        // When sprinting is obstructed allow the stamina to regenerate
        bool sprintingObstructed = false;
        bool reachedMaxSprintTimeThisCycle = false;

        // If sprint is to be applied then increment the sprint counter
        if (!AZ::IsClose(m_sprintVelocityAdjust, 1.f) && m_sprintHeldDuration < m_sprintMaxTime && m_sprintCooldownTimer == 0.f)
        {
            m_staminaIncreasing = false;

            // Cause the character to stand if trying to sprint while crouched and the setting is enabled
            if (m_crouchSprintCausesStanding && m_crouching && m_grounded)
            {
                m_standUpPidController.Reset();
                m_currentCrouchVelocity = 0.f;
                m_standingUpMove = true;
                m_crouchingDownMove = false;
                m_crouching = false;
                m_crouched = false;
                if (AZ::IsClose(m_cameraLocalZTravelDistance, -m_crouchDistance, 0.01f))
                    FirstPersonControllerComponentNotificationBus::Event(
                        GetEntityId(), &FirstPersonControllerComponentNotifications::OnStartedStanding);
            }

            // Figure out which of the scaled sprint velocity directions is the greatest
            float greatestSprintScale = 1.f;
            for (const float scale : { m_sprintScaleForward, m_sprintScaleBack, m_sprintScaleLeft, m_sprintScaleRight })
                if (abs(scale) > abs(greatestSprintScale))
                    greatestSprintScale = scale;

            if (m_sprintAccelValue >= 1.f)
            {
                if (greatestSprintScale >= 1.f)
                    m_sprintAccelAdjust = (m_sprintAccelValue - 1.f) / (greatestSprintScale - 1.f) * (m_sprintVelocityAdjust - 1.f) + 1.f;
                else
                    m_sprintAccelAdjust = (m_sprintAccelValue - 1.f) / (greatestSprintScale) * (m_sprintVelocityAdjust) + 1.f;
            }
            else
            {
                if (greatestSprintScale >= 1.f)
                    m_sprintAccelAdjust = (m_sprintAccelValue) / (greatestSprintScale - 1.f) * (m_sprintVelocityAdjust - 1.f);
                else
                    m_sprintAccelAdjust = (m_sprintAccelValue) / (greatestSprintScale) * (m_sprintVelocityAdjust);
            }

            if (m_sprintUsesStamina)
            {
                m_staminaDecreasing = true;
                if (m_correctedVelocityXY.IsClose(m_prevApplyVelocityXY) ||
                    m_correctedVelocityXY.GetLength() > m_prevApplyVelocityXY.GetLength())
                    m_sprintHeldDuration += deltaTime * (m_sprintVelocityAdjust - 1.f) / (greatestSprintScale - 1.f);
                else
                {
                    // Respond to the character's movement being obstructed by not rapidly reducing their stamina
                    const float correctedSprintVelocityAdjust =
                        m_sprintVelocityAdjust * m_correctedVelocityXY.GetLength() / m_prevApplyVelocityXY.GetLength();
                    if (correctedSprintVelocityAdjust > 1.f)
                        m_sprintHeldDuration += deltaTime * (correctedSprintVelocityAdjust - 1.f) / (greatestSprintScale - 1.f);
                    else
                    {
                        sprintingObstructed = true;
                        m_sprintVelocityAdjust = 1.f;
                        m_sprintAccelAdjust = 1.f;
                        m_staminaDecreasing = false;
                    }
                }
            }

            if (m_sprintHeldDuration >= m_sprintMaxTime)
            {
                reachedMaxSprintTimeThisCycle = true;
                m_sprintHeldDuration = m_sprintMaxTime;
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnStaminaReachedZero);
            }

            if (!sprintingObstructed)
                m_sprintPause = m_sprintPauseTime;
        }
        // If the sprint velocity isn't applied then decrement the sprint counter
        if (AZ::IsClose(m_sprintVelocityAdjust, 1.f) || (m_sprintHeldDuration == m_sprintMaxTime && !reachedMaxSprintTimeThisCycle) ||
            m_sprintCooldownTimer != 0.f)
        {
            m_staminaDecreasing = false;

            if (!m_sprintEnableToggle || !m_sprintToggleAutomatically)
                m_sprintInputEngaged = false;

            // Set the sprint acceleration adjust according to the local direction the character is moving
            if (!m_sprintStopAccelAdjustCaptured && inputTargetVelocityXY.IsZero())
            {
                // Figure out which of the scaled sprint velocity directions is the greatest
                float greatestSprintScale = 0.f;
                for (const float scale : { m_sprintScaleForward, m_sprintScaleBack, m_sprintScaleLeft, m_sprintScaleRight })
                    if (abs(scale) > abs(greatestSprintScale))
                        greatestSprintScale = scale;

                float lastAdjustScale = 1.f;
                if (m_instantVelocityRotation)
                {
                    if (m_velocityXCrossYDirection.GetZ() >= 0.f)
                        lastAdjustScale = CreateEllipseScaledVector(
                                              m_inputTargetVelocityXY.GetNormalized(),
                                              m_sprintScaleForward,
                                              m_sprintScaleBack,
                                              m_sprintScaleLeft,
                                              m_sprintScaleRight)
                                              .GetLength();
                    else
                        lastAdjustScale = CreateEllipseScaledVector(
                                              (-m_inputTargetVelocityXY).GetNormalized(),
                                              m_sprintScaleForward,
                                              m_sprintScaleBack,
                                              m_sprintScaleLeft,
                                              m_sprintScaleRight)
                                              .GetLength();
                }
                else
                {
                    if (m_velocityXCrossYDirection.GetZ() >= 0.f)
                        lastAdjustScale = CreateEllipseScaledVector(
                                              AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading)
                                                              .TransformVector(AZ::Vector3(m_inputTargetVelocityXY))
                                                              .GetNormalized()),
                                              m_sprintScaleForward,
                                              m_sprintScaleBack,
                                              m_sprintScaleLeft,
                                              m_sprintScaleRight)
                                              .GetLength();
                    else
                        lastAdjustScale = CreateEllipseScaledVector(
                                              AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading)
                                                              .TransformVector(AZ::Vector3(-m_inputTargetVelocityXY))
                                                              .GetNormalized()),
                                              m_sprintScaleForward,
                                              m_sprintScaleBack,
                                              m_sprintScaleLeft,
                                              m_sprintScaleRight)
                                              .GetLength();
                }

                if (m_sprintAccelValue >= 1.f)
                {
                    if (greatestSprintScale >= 1.f)
                        m_sprintAccelAdjust = (m_sprintAccelValue - 1.f) / (greatestSprintScale - 1.f) * (lastAdjustScale - 1.f) + 1.f;
                    else
                        m_sprintAccelAdjust = (m_sprintAccelValue - 1.f) / (greatestSprintScale) * (lastAdjustScale) + 1.f;
                }
                else
                {
                    if (greatestSprintScale >= 1.f)
                        m_sprintAccelAdjust = (m_sprintAccelValue) / (greatestSprintScale - 1.f) * (lastAdjustScale - 1.f);
                    else
                        m_sprintAccelAdjust = (m_sprintAccelValue) / (greatestSprintScale) * (lastAdjustScale);
                }

                m_sprintStopAccelAdjustCaptured = true;
            }
            else if (AZ::IsClose(m_sprintAccumulatedAccel, 0.f) && AZ::IsClose(m_sprintVelocityAdjust, 1.f))
                m_sprintAccumulatedAccel = 0.f;

            if (m_sprintAccumulatedAccel <= 0.f)
            {
                m_sprintStopAccelAdjustCaptured = false;
                m_sprintAccelAdjust = 1.f;
            }

            // When the sprint held duration exceeds the maximum sprint time then initiate the cooldown period
            if (m_sprintHeldDuration >= m_sprintMaxTime && m_sprintCooldownTimer == 0.f)
            {
                m_sprintVelocityAdjust = 1.f;
                m_sprintCooldownTimer = m_sprintTotalCooldownTime;
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnCooldownStarted);
            }

            m_sprintPause -= deltaTime;
            if (m_sprintPause < 0.f)
                m_sprintPause = 0.f;

            if (m_sprintPause == 0.f && m_sprintCooldownTimer == 0.f && m_regenerateStaminaAutomatically && m_sprintHeldDuration > 0.f)
            {
                // Decrement the sprint held duration at a rate which makes it so that the stamina
                // will regenerate when nearly depleted at the same time it would take if waiting the cooldown time.
                // Decrement this value by only deltaTime if you wish to instead use m_sprintPause
                // to achieve the same timing but instead through the use of a pause.
                m_sprintHeldDuration -= deltaTime * ((m_sprintMaxTime + m_sprintPauseTime) / m_sprintTotalCooldownTime) * m_sprintRegenRate;
                m_staminaIncreasing = true;

                if (m_sprintHeldDuration <= 0.f)
                {
                    m_sprintHeldDuration = 0.f;
                    FirstPersonControllerComponentNotificationBus::Event(
                        GetEntityId(), &FirstPersonControllerComponentNotifications::OnStaminaCapped);
                }
            }
            else
                m_staminaIncreasing = false;

            if (m_sprintCooldownTimer != 0.f)
            {
                m_sprintCooldownTimer -= deltaTime;
                if (m_sprintCooldownTimer <= 0.f)
                {
                    m_sprintCooldownTimer = 0.f;
                    m_sprintPause = 0.f;
                    FirstPersonControllerComponentNotificationBus::Event(
                        GetEntityId(), &FirstPersonControllerComponentNotifications::OnCooldownDone);
                    if (m_regenerateStaminaAutomatically)
                    {
                        m_sprintHeldDuration = 0.f;
                        m_staminaIncreasing = true;
                        FirstPersonControllerComponentNotificationBus::Event(
                            GetEntityId(), &FirstPersonControllerComponentNotifications::OnStaminaCapped);
                    }
                }
            }
        }

        if (m_sprintMaxTime != 0.f)
            m_staminaPercentage = 100.f * (m_sprintMaxTime - m_sprintHeldDuration) / m_sprintMaxTime;
        else
            m_staminaPercentage = 0.f;
        // AZ_Printf("First Person Controller Component", "Stamina = %.10f\%", m_staminaPercentage);
    }

    void FirstPersonControllerComponent::CrouchManager(const float deltaTime)
    {
        if (m_activeCameraEntity == nullptr)
            return;

        AZ::TransformInterface* cameraTransform = m_activeCameraEntity->GetTransform();

        // Determine the latest sprint input value
        if (!m_sprintEnableToggle)
            m_sprintInputEngaged = m_sprintEffectiveValue != 0.f ? true : false;

        if (m_crouchEnableToggle && (m_grounded || m_crouching || m_crouchWhenNotGrounded) && !m_crouchScriptLocked &&
            m_crouchPrevValue == 0.f && m_crouchValue == 1.f)
        {
            m_crouching = !m_crouching;
        }
        else if (!m_crouchEnableToggle && (m_grounded || m_crouching) && !m_crouchScriptLocked)
        {
            if (m_crouchValue != 0.f &&
                ((!m_sprintInputEngaged || !m_crouchSprintCausesStanding) ||
                 ((m_crouchPriorityWhenSprintPressed) && (m_standing || m_crouching))) &&
                (m_jumpValue == 0.f || !m_crouchJumpCausesStanding || (m_jumpReqRepress && (m_standing || m_crouching))))
                m_crouching = true;
            else
                m_crouching = false;
        }

        // If the crouch key takes priority when the sprint key is held and we're attempting to crouch
        // while the sprint key is being pressed then stop the sprinting and continue crouching
        if (m_crouchPriorityWhenSprintPressed && !m_sprintWhileCrouched && m_sprintInputEngaged && m_crouching &&
            m_cameraLocalZTravelDistance > -1.f * m_crouchDistance)
        {
            m_sprintInputEngaged = false;
            m_sprintEffectiveValue = 0.f;
            if (m_sprintEnableToggle && m_sprintToggleAutomatically && m_sprintAutoToggleOutOfCrouch)
                m_sprintAutoToggleQueued = true;
        }
        // Otherwise if the crouch key does not take priority when the sprint key is held,
        // and we are attempting to crouch while the sprint key is held, then do not crouch
        else if (
            !m_crouchPriorityWhenSprintPressed && m_sprintInputEngaged && m_grounded && m_crouching &&
            m_cameraLocalZTravelDistance > -1.f * m_crouchDistance)
            m_crouching = false;

        // Determine if starting or switching to crouch down movement.
        const bool isStartingCrouchDown = m_crouching && !m_crouchingDownMove &&
            (m_standing || AZ::IsClose(m_cameraLocalZTravelDistance, 0.f, 0.01f) ||
             m_cameraLocalZTravelDistance > -m_crouchDistance + 0.01f);
        const bool isSwitchingToCrouchDown = m_crouching && m_standingUpMove;
        // Start or switch to crouch down movement
        if (isStartingCrouchDown || isSwitchingToCrouchDown)
        {
            // Reset the PID controller for fresh crouch down computation, set velocity to zero as PID handles acceleration
            m_crouchDownPidController.Reset();
            m_currentCrouchVelocity = 0.f;
            m_crouchingDownMove = true;
            m_standingUpMove = false;
            m_standing = false;
            m_crouched = false;
            if (AZ::IsClose(m_cameraLocalZTravelDistance, 0.f, 0.01f))
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnStartedCrouching);
        }

        // Handle ongoing crouch down movement using PID control
        if (m_crouchingDownMove)
        {
            // Define fixed reference substep size for timestep independence (hardcoded for 120Hz)
            static constexpr float ReferenceSubDeltaTime = 1.f / 120.f;
            // Calculate the number of substeps required to cover the full deltaTime.
            // Ceiling used to round up the ratio (deltaTime / ReferenceSubDeltaTime).
            const AZ::u32 numSubsteps = aznumeric_cast<AZ::u32>(std::ceil(deltaTime / ReferenceSubDeltaTime));
            // Calculate actual sub-delta time for each substep by dividing the full deltaTime evenly across the calculated numSubSteps.
            const float subDeltaTime = deltaTime / numSubsteps;

            // Define position tolerance. Set to 2% of the total crouch distance to determine when the position is "close enough".
            // This prevents minor floating-point errors or small oscillations from delaying state transitions.
            const float crouchPositionTolerance = 0.02f * fabs(m_crouchDistance);
            // Define velocity tolerance. A small threshold (0.1 m/s) to check if velocity has sufficiently damped near zero,
            // indicating the movement has stabilized and is not still accelerating or oscillating.
            static constexpr float CrouchVelocityTolerance = 0.1f;
            // Define settle duration. 200ms period after tolerances are met to allow any residual PID damping or minor adjustments
            // to occur, ensuring smooth stopping without abrupt snaps or state changes.
            static constexpr float CrouchSettleDuration = 0.2f;

            // Target Z offset for crouch: Negative distance to lower camera
            const float targetLocalZOffset = -m_crouchDistance;

            // Substep loop divides deltaTime into smaller substeps for the PID computation, velocity update,
            // and camera distance calculation for framerate/timestep-independence.
            for (AZ::u32 substep = 0; substep < numSubsteps; ++substep)
            {
                const float currentZError = targetLocalZOffset - m_cameraLocalZTravelDistance;
                const float zAcceleration = m_crouchDownPidController.Output(currentZError, subDeltaTime, m_cameraLocalZTravelDistance);
                m_currentCrouchVelocity += zAcceleration * subDeltaTime;
                const float cameraTravelDelta = m_currentCrouchVelocity * subDeltaTime;
                m_cameraLocalZTravelDistance += cameraTravelDelta;
            }

            // Update capsule height based on current Z travel (ensures collider matches visual crouch)
            m_capsuleCurrentHeight = m_capsuleHeight + m_cameraLocalZTravelDistance;
            if (m_capsuleCurrentHeight < (2.f * m_capsuleRadius + 0.00001f))
                m_capsuleCurrentHeight = 2.f * m_capsuleRadius + 0.00001f;
            float stepHeight = 0.f;
            Physics::CharacterRequestBus::EventResult(stepHeight, GetEntityId(), &Physics::CharacterRequestBus::Events::GetStepHeight);
            if (m_capsuleCurrentHeight < (stepHeight + 0.00001f))
                m_capsuleCurrentHeight = stepHeight + 0.00001f;

            // Resize the PhysX character controller capsule to match current height
            PhysX::CharacterControllerRequestBus::Event(
                GetEntityId(), &PhysX::CharacterControllerRequestBus::Events::Resize, m_capsuleCurrentHeight);
            if ((!m_networkFPCEnabled || !m_isServer) &&
                (IsCameraChildOfCharacter() || (m_networkFPCEnabled && m_networkFPCKeepCameraAtCharacter)))
            {
                cameraTransform->SetLocalZ(m_eyeHeight + m_cameraLocalZTravelDistance);
                m_cameraLocalZOverwritten = true;
            }

            // Post-update error for settle check
            const float currentZError = targetLocalZOffset - m_cameraLocalZTravelDistance;
            // Check if within tolerance for position and velocity to start settling
            if (fabs(currentZError) < crouchPositionTolerance && fabs(m_currentCrouchVelocity) < CrouchVelocityTolerance)
            {
                // Accumulate settle time
                m_crouchDownSettleTimer += deltaTime;
                // Complete settle if duration met. Reset velocity, end movement, set crouched state, and notify
                if (m_crouchDownSettleTimer >= CrouchSettleDuration)
                {
                    m_cameraLocalZTravelDistance = targetLocalZOffset;
                    m_currentCrouchVelocity = 0.f;
                    m_crouchingDownMove = false;
                    m_crouched = true;
                    m_crouchDownSettleTimer = 0.f;
                    FirstPersonControllerComponentNotificationBus::Event(
                        GetEntityId(), &FirstPersonControllerComponentNotifications::OnCrouched);
                }
            }
            else
            {
                // Reset settle timer if not within tolerance
                m_crouchDownSettleTimer = 0.f;
            }
        }
        // Determine if starting or switching to stand up movement.
        const bool isStartingStandUp = !m_crouching && !m_standingUpMove &&
            (m_crouched || AZ::IsClose(m_cameraLocalZTravelDistance, -m_crouchDistance, 0.01f) ||
             fabs(m_cameraLocalZTravelDistance) > 0.01f);
        const bool isSwitchingToStandUp = !m_crouching && m_crouchingDownMove;
        // Start or switch to stand up movement if conditions are met
        if (isStartingStandUp || isSwitchingToStandUp)
        {
            // Reset the PID controller for fresh stand up computation
            // Reset the PID controller for fresh stand up computation, set velocity to zero as PID handles acceleration
            m_standUpPidController.Reset();
            m_currentCrouchVelocity = 0.f;
            m_standingUpMove = true;
            m_crouchingDownMove = false;
            m_crouched = false;
            if (AZ::IsClose(m_cameraLocalZTravelDistance, -m_crouchDistance, 0.01f))
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnStartedStanding);
        }

        if (m_standingUpMove)
        {
            // Define fixed reference substep size for timestep independence (hardcoded for 120Hz)
            static constexpr float ReferenceSubDeltaTime = 1.f / 120.f;
            // Calculate the number of substeps required to cover the full deltaTime.
            // Ceiling used to round up the ratio (deltaTime / ReferenceSubDeltaTime).
            const AZ::u32 numSubsteps = aznumeric_cast<AZ::u32>(std::ceil(deltaTime / ReferenceSubDeltaTime));
            // Calculate actual sub-delta time for each substep by dividing the full deltaTime evenly across the calculated numSubSteps.
            const float subDeltaTime = deltaTime / numSubsteps;

            // Define tolerances similar to crouch down for consistency
            const float crouchPositionTolerance = 0.02f * fabs(m_crouchDistance);
            static constexpr float CrouchVelocityTolerance = 0.1f;
            // 200ms standing settle time
            static constexpr float CrouchSettleDuration = 0.2f;
            // Early standing flag. Set if close enough to target for responsive feel
            const float earlyStandThreshold = 0.1f * fabs(m_crouchDistance);

            // Perform head obstruction check to prevent standing into obstacles
            auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();
            AZ::Transform sphereCastPose = AZ::Transform::CreateIdentity();
            sphereCastPose.SetTranslation(
                GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                AZ::Vector3::CreateAxisZ(m_capsuleCurrentHeight - m_capsuleRadius));
            AZ::Vector3 sphereCastDirection = AZ::Vector3::CreateAxisZ();
            // Adjust pose and direction if custom axis is used for sphere casts
            if (m_sphereCastsAxisDirectionPose != AZ::Vector3::CreateAxisZ())
            {
                sphereCastDirection = m_sphereCastsAxisDirectionPose;
                if (m_sphereCastsAxisDirectionPose.GetZ() >= 0.f)
                    sphereCastPose.SetTranslation(
                        GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                        AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(), m_sphereCastsAxisDirectionPose)
                            .TransformVector(AZ::Vector3::CreateAxisZ(m_capsuleCurrentHeight - m_capsuleRadius)));
                else
                    sphereCastPose.SetTranslation(
                        GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                        AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(-1.f), m_sphereCastsAxisDirectionPose)
                            .TransformVector(-AZ::Vector3::CreateAxisZ(m_capsuleCurrentHeight - m_capsuleRadius)));
            }
            AzPhysics::ShapeCastRequest request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
                m_capsuleRadius,
                sphereCastPose,
                sphereCastDirection,
                m_uncrouchHeadSphereCastOffset,
                AzPhysics::SceneQuery::QueryType::StaticAndDynamic,
                m_standCollisionGroup,
                [this](const AzPhysics::SimulatedBody* body, [[maybe_unused]] const Physics::Shape* shape)
                {
                    const AZ::EntityId bodyId = body->GetEntityId();
                    if (bodyId == GetEntityId())
                        return AzPhysics::SceneQuery::QueryHitType::None;
                    for (AZ::EntityId id : m_children)
                        if (bodyId == id)
                            return AzPhysics::SceneQuery::QueryHitType::None;
                    if (m_standIgnoreDynamicRigidBodies)
                    {
                        AzPhysics::RigidBody* bodyHit = nullptr;
                        Physics::RigidBodyRequestBus::EventResult(bodyHit, bodyId, &Physics::RigidBodyRequests::GetRigidBody);
                        if (bodyHit != nullptr && !bodyHit->IsKinematic())
                            return AzPhysics::SceneQuery::QueryHitType::None;
                    }
                    return AzPhysics::SceneQuery::QueryHitType::Touch;
                });
            request.m_reportMultipleHits = true;
            AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
            AzPhysics::SceneQueryHits hits = sceneInterface->QueryScene(sceneHandle, &request);

            m_standPreventedEntityIds.clear();
            if (hits)
                for (AzPhysics::SceneQueryHit hit : hits.m_hits)
                    m_standPreventedEntityIds.push_back(hit.m_entityId);

            // Bail if something is detected above the player
            if (hits || m_standPreventedViaScript)
            {
                m_standPrevented = true;
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnStandPrevented);
                // Stop on obstruction
                m_currentCrouchVelocity = 0.f;
            }
            else
            {
                m_standPrevented = false;

                // Target Z offset for standing: Reset to zero
                static constexpr float TargetLocalZOffset = 0.f;

                // Substep loop divides deltaTime into smaller substeps for the PID computation, velocity update,
                // and camera distance calculation for framerate/timestep-independence.
                for (AZ::u32 substep = 0; substep < numSubsteps; ++substep)
                {
                    const float currentZError = TargetLocalZOffset - m_cameraLocalZTravelDistance;
                    const float zAcceleration = m_standUpPidController.Output(currentZError, subDeltaTime, m_cameraLocalZTravelDistance);
                    m_currentCrouchVelocity += zAcceleration * subDeltaTime;
                    const float cameraTravelDelta = m_currentCrouchVelocity * subDeltaTime;
                    m_cameraLocalZTravelDistance += cameraTravelDelta;
                }

                // Capsule update (max height guard)
                m_capsuleCurrentHeight = m_capsuleHeight + m_cameraLocalZTravelDistance;
                if (m_capsuleCurrentHeight > m_capsuleHeight)
                    m_capsuleCurrentHeight = m_capsuleHeight;
                PhysX::CharacterControllerRequestBus::Event(
                    GetEntityId(), &PhysX::CharacterControllerRequestBus::Events::Resize, m_capsuleCurrentHeight);
                if ((!m_networkFPCEnabled || !m_isServer) &&
                    (IsCameraChildOfCharacter() || (m_networkFPCEnabled && m_networkFPCKeepCameraAtCharacter)))
                {
                    cameraTransform->SetLocalZ(m_eyeHeight + m_cameraLocalZTravelDistance);
                    m_cameraLocalZOverwritten = true;
                }

                // Early standing for speed
                const float postZError = TargetLocalZOffset - m_cameraLocalZTravelDistance;
                if (!m_standing && fabs(postZError) < earlyStandThreshold)
                    m_standing = true;

                // Settle check. If within tolerance, accumulate time
                if (fabs(postZError) < crouchPositionTolerance && fabs(m_currentCrouchVelocity) < CrouchVelocityTolerance)
                {
                    // Accumulate settle time. Allows final damping before state change.
                    m_standUpSettleTimer += deltaTime;
                    // Complete if settled. Reset velocity, end movement, set standing
                    if (m_standUpSettleTimer >= CrouchSettleDuration)
                    {
                        m_cameraLocalZTravelDistance = TargetLocalZOffset;
                        m_currentCrouchVelocity = 0.f;
                        m_standingUpMove = false;
                        m_standUpSettleTimer = 0.f;
                        FirstPersonControllerComponentNotificationBus::Event(
                            GetEntityId(), &FirstPersonControllerComponentNotifications::OnStoodUp);
                    }
                }
                else
                    m_standUpSettleTimer = 0.f;
            }
        }
        m_crouchPrevValue = m_crouchValue;
    }

    void FirstPersonControllerComponent::UpdateVelocityXY(const float deltaTime)
    {
        // So long as the character is grounded or depending on how the update X&Y velocity while jumping
        // boolean values are set, and based on the state of jumping/falling, update the X&Y velocity accordingly
        if (!(m_grounded || (m_updateXYAscending && m_updateXYDescending && !m_updateXYOnlyNearGround) ||
              ((m_updateXYAscending && m_applyVelocityZ >= 0.f) && (!m_updateXYOnlyNearGround || m_groundClose)) ||
              ((m_updateXYDescending && m_applyVelocityZ <= 0.f) && (!m_updateXYOnlyNearGround || m_groundClose))))
            return;

        float forwardBack = m_forwardValue * m_forwardScale + -1.f * m_backValue * m_backScale;
        float leftRight = -1.f * m_leftValue * m_leftScale + m_rightValue * m_rightScale;

        if (m_forwardBackCancelOut && m_forwardValue != 0.f && m_backValue != 0.f)
            forwardBack = 0.f;

        // Remove the scale factor since it's going to be applied after the normalization
        if (forwardBack > 0.f && m_forwardScale != 0.f)
            forwardBack /= m_forwardScale;
        else if (forwardBack < 0.f && m_forwardScale != 0.f)
            forwardBack /= m_backScale;

        // If the character is being flipped upside-down then flip the X&Y movement
        if (m_velocityXCrossYDirection.GetZ() < 0.f)
        {
            forwardBack *= -1.f;
            leftRight *= -1.f;
        }

        if (leftRight > 0.f && m_forwardScale != 0.f)
            leftRight /= m_rightScale;
        else if (leftRight < 0.f && m_forwardScale != 0.f)
            leftRight /= m_leftScale;

        AZ::Vector2 inputTargetVelocityXY = AZ::Vector2(leftRight, forwardBack);

        // Normalize the vector if its magnitude is greater than 1 and then scale it
        if ((forwardBack || leftRight) && (forwardBack * forwardBack + leftRight * leftRight) > 1.f)
            inputTargetVelocityXY.Normalize();

        if (m_velocityXCrossYDirection.GetZ() >= 0.f)
            inputTargetVelocityXY =
                CreateEllipseScaledVector(inputTargetVelocityXY, m_forwardScale, m_backScale, m_leftScale, m_rightScale);
        else
            inputTargetVelocityXY =
                -CreateEllipseScaledVector((-inputTargetVelocityXY), m_forwardScale, m_backScale, m_leftScale, m_rightScale);

        // Call the sprint manager
        if (!m_scriptSetsTargetVelocityXY)
            SprintManager(inputTargetVelocityXY, deltaTime);

        // Apply the speed, sprint factor, and crouch factor
        if (m_standing)
            inputTargetVelocityXY *= m_speed * m_sprintVelocityAdjust;
        else if (m_sprintWhileCrouched && !m_standing)
            inputTargetVelocityXY *= m_speed * m_sprintVelocityAdjust * m_crouchScale;
        else
            inputTargetVelocityXY *= m_speed * m_crouchScale;

        if (m_scriptSetsTargetVelocityXY)
        {
            inputTargetVelocityXY = m_scriptTargetVelocityXY;
            SprintManager(inputTargetVelocityXY, deltaTime);
        }
        else
            m_scriptTargetVelocityXY = inputTargetVelocityXY;

        // Rotate the input target velocity vector so that it can be compared against the applied velocity
        const AZ::Vector2 inputTargetVelocityXYWorld =
            AZ::Vector2(AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(AZ::Vector3(inputTargetVelocityXY)));

        // Obtain the last applied velocity if the input target velocity changed
        if ((m_instantVelocityRotation ? (m_inputTargetVelocityXY != inputTargetVelocityXY)
                                       : (m_inputTargetVelocityXY != inputTargetVelocityXYWorld)) ||
            (!m_velocityXYIgnoresObstacles && m_velocityFromImpulse.IsZero() && m_linearImpulse.IsZero() && m_velocityXYObstructed) ||
            (AZ::GetSign(m_prevVelocityXCrossYDirection.GetZ()) != AZ::GetSign(m_velocityXCrossYDirection.GetZ())) ||
            (m_sprintPrevEffectiveValue != m_sprintEffectiveValue) || (!m_velocityFromImpulse.IsZero()))
        {
            if (m_instantVelocityRotation)
            {
                // Set the input target velocity to the new one
                m_inputTargetVelocityXY = inputTargetVelocityXY;
                // Store the last applied velocity to be used for the lerping
                if (!m_velocityXYIgnoresObstacles && m_velocityFromImpulse.IsZero() && m_linearImpulse.IsZero() && m_velocityXYObstructed)
                {
                    m_applyVelocityXY = AZ::Vector2(m_correctedVelocityXY);
                    m_correctedVelocityXY = AZ::Vector2::CreateZero();
                }
                m_prevApplyVelocityXY =
                    AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(AZ::Vector3(m_applyVelocityXY)));
            }
            else
            {
                // Set the input target velocity to the new one
                m_inputTargetVelocityXY = inputTargetVelocityXYWorld;
                // Store the last applied velocity to be used for the lerping
                if (!m_velocityXYIgnoresObstacles && m_velocityFromImpulse.IsZero() && m_linearImpulse.IsZero() && m_velocityXYObstructed)
                    m_applyVelocityXY = AZ::Vector2(m_correctedVelocityXY);

                m_prevApplyVelocityXY = m_applyVelocityXY;
            }

            // Capture the current sprint effective value to compare against next time
            m_sprintPrevEffectiveValue = m_sprintEffectiveValue;

            // Once the character's movement gets flipped on Z, m_prevApplyVelocityXY needs to be flipped,
            // so long as it hasn't occured around the world's X axis
            if (AZ::GetSign(m_prevVelocityXCrossYDirection.GetZ()) != AZ::GetSign(m_velocityXCrossYDirection.GetZ()) &&
                !AZ::IsClose(m_velocityXCrossYDirection.GetY(), 0.f))
                m_prevApplyVelocityXY *= -1.f;

            // Reset the lerp time since the input target velocity changed
            m_lerpTime = 0.f;
        }

        m_prevVelocityXCrossYDirection = m_velocityXCrossYDirection;

        // Logic to determine if the lateral velocity on X&Y when jumping on inclines is to be captured
        if (!m_grounded && !m_jumpInclineVelocityXYCaptured && m_velocityXCrossYTracksNormal && !m_instantVelocityRotation)
        {
            const AZ::Vector3 groundCloseSumNormals = GetGroundCloseSumNormalsDirection();
            // If either moving up inclines isn't slowed or the character is jumping down an incline, then capture the velocity on X&Y
            if ((groundCloseSumNormals != m_velocityZPosDirection && !groundCloseSumNormals.IsZero()) &&
                ((!m_movingUpInclineSlowed) ||
                 (m_movingUpInclineSlowed &&
                  AZ::Vector3(m_targetVelocity.GetX(), m_targetVelocity.GetY(), 0.f).Angle(groundCloseSumNormals) < AZ::Constants::HalfPi)))
            {
                // Capture the X&Y components of the velocity vector when jumping on an inclined surface
                m_prevApplyVelocityXY = AZ::Vector2(m_targetVelocity.GetX(), m_targetVelocity.GetY());
                m_applyVelocityXY = m_prevApplyVelocityXY;
                // Set the flag which says that the lateral velocity has been captured
                m_jumpInclineVelocityXYCaptured = true;
                // Set the lerp time to zero since the a new initial velocity is to be used inside LerpVelocityXY()
                m_lerpTime = 0.f;
            }
        }
        else if (m_grounded)
            m_jumpInclineVelocityXYCaptured = false;

        // Lerp to the velocity if we're not already there
        if (m_applyVelocityXY != inputTargetVelocityXYWorld)
        {
            if (m_instantVelocityRotation)
                m_applyVelocityXY = AZ::Vector2(AZ::Quaternion::CreateRotationZ(m_currentHeading)
                                                    .TransformVector(AZ::Vector3(LerpVelocityXY(inputTargetVelocityXY, deltaTime))));
            else
                m_applyVelocityXY = LerpVelocityXY(inputTargetVelocityXYWorld, deltaTime);
            // Capture the state of the member variables that get modified in LerpVelocityXY(...)
            const auto backup = AZStd::make_tuple(
                m_totalLerpTime,
                m_lerpTime,
                m_opposingDecelFactorApplied,
                m_accelerating,
                m_decelerationFactorApplied,
                m_decelerationFactor,
                m_sprintAccumulatedAccel);
            // Compute the next likely apply velocity XY
            if (m_instantVelocityRotation)
                m_nextLikelyApplyVelocityXY =
                    AZ::Vector2(AZ::Quaternion::CreateRotationZ(m_currentHeading)
                                    .TransformVector(AZ::Vector3(LerpVelocityXY(inputTargetVelocityXY, deltaTime))));
            else
                m_nextLikelyApplyVelocityXY = LerpVelocityXY(inputTargetVelocityXYWorld, deltaTime);
            // Retrieve the values of the member variables from before
            AZStd::tie(
                m_totalLerpTime,
                m_lerpTime,
                m_opposingDecelFactorApplied,
                m_accelerating,
                m_decelerationFactorApplied,
                m_decelerationFactor,
                m_sprintAccumulatedAccel) = backup;
        }
        else
        {
            m_accelerating = false;
            m_decelerationFactorApplied = false;
            m_opposingDecelFactorApplied = false;
        }

        // Debug print statement to observe the acceleration
        // static AZ::Vector2 prevVelocity = m_applyVelocityXY;
        // AZ_Printf("First Person Controller Component", "dv/dt = %.10f", prevVelocity.GetDistance(m_applyVelocityXY)/deltaTime);
        // prevVelocity = m_applyVelocityXY;
    }

    // Update m_velocityXCrossYDirection based on the sum of the normal vectors beneath the character
    void FirstPersonControllerComponent::AcquireSumOfGroundNormals()
    {
        if (m_velocityXCrossYTracksNormal)
        {
            if (m_grounded || m_coyoteTime == 0.f || !m_coyoteTimeTracksLastNormal || m_applyGravityDuringCoyoteTime)
            {
                SetVelocityXCrossYDirection(GetGroundSumNormalsDirection());
                if (m_coyoteTimeTracksLastNormal)
                    m_coyoteVelocityXCrossYDirection = m_velocityXCrossYDirection;
            }
            else if (m_airTime < m_coyoteTime && !m_ungroundedDueToJump && m_coyoteTimeTracksLastNormal)
                SetVelocityXCrossYDirection(m_coyoteVelocityXCrossYDirection);
            else
            {
                SetVelocityXCrossYDirection(GetGroundSumNormalsDirection());
                if (m_coyoteTimeTracksLastNormal)
                    m_coyoteVelocityXCrossYDirection = m_velocityXCrossYDirection;
            }
        }
    }

    void FirstPersonControllerComponent::CheckCharacterMovementObstructed()
    {
        // Get the current velocity to determine if something was hit
        if (!m_networkFPCEnabled)
            Physics::CharacterRequestBus::EventResult(
                m_physicsReportedVelocity, GetEntityId(), &Physics::CharacterRequestBus::Events::GetVelocity);
        else
        {
            if (!m_performedPhysicsVelocitySample)
                m_sampledPhysicsVelocity = m_physicsReportedVelocity;

            m_physicsReportedVelocity = m_sampledPhysicsVelocity;
            m_sampledPhysicsVelocity = AZ::Vector3::CreateZero();
            m_performedPhysicsVelocitySample = false;
        }

        if (!m_targetVelocity.IsClose(m_physicsReportedVelocity, m_velocityCloseTolerance))
        {
            m_velocityXYObstructed = true;

            if (m_velocityXCrossYDirection.IsClose(AZ::Vector3::CreateAxisZ()))
            {
                AZ::Vector3 addVelocityHeading = m_addVelocityHeading;
                if (!addVelocityHeading.IsZero())
                    addVelocityHeading = AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(m_addVelocityHeading);
                if (m_networkFPCEnabled && m_applyVelocityXY.IsZero() && m_addVelocityWorld.IsZero() && addVelocityHeading.IsZero())
                    m_correctedVelocityXY = m_applyVelocityXY + AZ::Vector2(m_addVelocityWorld) + AZ::Vector2(addVelocityHeading);
                else
                    m_correctedVelocityXY = AZ::Vector2(m_physicsReportedVelocity);
            }
            else
            {
                m_correctedVelocityXY = AZ::Vector2(
                    m_physicsReportedVelocity.Dot(TiltVectorXCrossY(AZ::Vector2::CreateAxisX(), m_velocityXCrossYDirection)),
                    m_physicsReportedVelocity.Dot(TiltVectorXCrossY(AZ::Vector2::CreateAxisY(), m_velocityXCrossYDirection)));
                if (m_networkFPCEnabled && m_applyVelocityXY.IsZero())
                    m_correctedVelocityXY = m_applyVelocityXY;
            }

            if (m_velocityZPosDirection == AZ::Vector3::CreateAxisZ())
                m_correctedVelocityZ = m_physicsReportedVelocity.GetZ();
            else
                m_correctedVelocityZ = m_physicsReportedVelocity.Dot(m_velocityZPosDirection);

            if (!m_gravityIgnoresObstacles && !m_targetVelocity.IsClose(m_physicsReportedVelocity, m_velocityCloseToleranceGravity) &&
                m_targetVelocity.Dot(m_velocityZPosDirection) < 0.f &&
                AZ::IsClose(m_physicsReportedVelocity.Dot(m_velocityZPosDirection), 0.f))
            {
                // Gravity needs to be prevented for two ticks in a row to prevent exploitable behavior
                if (m_gravityPrevented[0])
                {
                    m_gravityPrevented[1] = true;
                    FirstPersonControllerComponentNotificationBus::Event(
                        GetEntityId(), &FirstPersonControllerComponentNotifications::OnCharacterGravityObstructed);
                }
                else
                    m_gravityPrevented[0] = true;
            }
            else
                m_gravityPrevented[0] = m_gravityPrevented[1] = false;

            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnVelocityXYObstructed);
        }
        else
        {
            if (m_velocityXCrossYDirection.IsClose(AZ::Vector3::CreateAxisZ()))
            {
                // Create a temporary addVelocityHeading variable since it will be manipulated (rotated),
                // m_addVelocityHeading isn't manipulated since users of its getter likely expect it to be unaltered
                AZ::Vector3 addVelocityHeading = m_addVelocityHeading;
                // Rotate addVelocityHeading so it's with respect to the character's heading
                if (!addVelocityHeading.IsZero())
                    addVelocityHeading = AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(m_addVelocityHeading);

                m_correctedVelocityXY = m_applyVelocityXY + AZ::Vector2(m_addVelocityWorld) + AZ::Vector2(addVelocityHeading);
                m_correctedVelocityZ = m_applyVelocityZ + m_addVelocityWorld.GetZ() + m_addVelocityHeading.GetZ();
                m_velocityXYObstructed = false;
            }
            else
            {
                // In order to account for the m_addVelocity variables when m_velocityXCrossYDirection isn't +Z
                // there would need to be an inverse TiltVectorXCrossY(...) method
                m_correctedVelocityXY = m_applyVelocityXY;
                m_correctedVelocityZ = m_applyVelocityZ;
                m_velocityXYObstructed = false;
            }
        }
    }

    void FirstPersonControllerComponent::CheckGrounded(const float deltaTime)
    {
        auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();

        if (!m_prevNTicksGrounded.empty())
        {
            // Shift the last grounded check through the prevNTickGrounded vector
            AZStd::rotate(m_prevNTicksGrounded.rbegin(), m_prevNTicksGrounded.rbegin() + 1, m_prevNTicksGrounded.rend());
            // Used to determine when event notifications occur
            m_prevNTicksGrounded.front() = m_grounded;
        }
        const bool prevGroundClose = m_groundClose;

        AZ::Transform sphereCastPose = AZ::Transform::CreateIdentity();

        // Move the sphere to the location of the character and apply the Z offset
        sphereCastPose.SetTranslation(
            GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
            AZ::Vector3::CreateAxisZ((1.f + m_groundSphereCastsRadiusPercentageIncrease / 100.f) * m_capsuleRadius));

        AZ::Vector3 sphereCastDirection = AZ::Vector3::CreateAxisZ(-1.f);

        // Adjust the pose and direction of the sphere cast based on m_sphereCastsAxisDirectionPose
        if (m_sphereCastsAxisDirectionPose != AZ::Vector3::CreateAxisZ())
        {
            sphereCastDirection = -m_sphereCastsAxisDirectionPose;
            if (m_sphereCastsAxisDirectionPose.GetZ() >= 0.f)
                sphereCastPose.SetTranslation(
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                    AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(), m_sphereCastsAxisDirectionPose)
                        .TransformVector(
                            AZ::Vector3::CreateAxisZ((1.f + m_groundSphereCastsRadiusPercentageIncrease / 100.f) * m_capsuleRadius)));
            else
                sphereCastPose.SetTranslation(
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                    AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(-1.f), m_sphereCastsAxisDirectionPose)
                        .TransformVector(
                            -AZ::Vector3::CreateAxisZ((1.f + m_groundSphereCastsRadiusPercentageIncrease / 100.f) * m_capsuleRadius)));
        }

        AZStd::vector<AzPhysics::SceneQueryHit> steepNormals;

        // Disregard intersections with the character's collider and its child entities
        auto selfChildEntityCheck = [this](const AzPhysics::SimulatedBody* body, [[maybe_unused]] const Physics::Shape* shape)
        {
            const AZ::EntityId bodyId = body->GetEntityId();
            if (bodyId == GetEntityId())
                return AzPhysics::SceneQuery::QueryHitType::None;

            for (AZ::EntityId id : m_children)
            {
                if (bodyId == id)
                    return AzPhysics::SceneQuery::QueryHitType::None;
            }
            return AzPhysics::SceneQuery::QueryHitType::Touch;
        };

        // Enumerator for packing the scene query hit vectors
        enum groundSphereCasts : AZ::u8
        {
            grounded = 0,
            groundClose = 1,
            coyoteTimeGroundClose = 2,
        };

        groundSphereCasts groundedGroundCloseOrGroundCloseCoyoteTime = groundClose;

        // Another filter to detect the distance and to see if it's a steep slope
        auto slopeEntityCheck = [this, &steepNormals, &groundedGroundCloseOrGroundCloseCoyoteTime](AzPhysics::SceneQueryHit& hit)
        {
            // Filter out hits that are further than the grounded sphere cast offset for the regular grounded check
            if (groundedGroundCloseOrGroundCloseCoyoteTime == grounded &&
                ((m_networkFPCEnabled && hit.m_distance > m_groundedSphereCastOffset + m_groundedExtraOffsetMultiplayerDynamic) ||
                 (!m_networkFPCEnabled && hit.m_distance > m_groundedSphereCastOffset)))
                return true;

            if (m_networkFPCEnabled && groundedGroundCloseOrGroundCloseCoyoteTime == grounded &&
                hit.m_distance > m_groundedSphereCastOffset)
            {
                // Allow dynamic rigid bodies to report as a valid ground at a farther distance
                AzPhysics::RigidBody* bodyHit = NULL;
                Physics::RigidBodyRequestBus::EventResult(bodyHit, hit.m_entityId, &Physics::RigidBodyRequests::GetRigidBody);
                // Don't apply the extra distance to static or kinematic rigid bodies
                if (bodyHit == NULL || bodyHit->IsKinematic())
                    return true;
            }

            // Append to the steep normals vector, to be checked if their sum is enough to be be considered a valid ground
            if (groundedGroundCloseOrGroundCloseCoyoteTime == grounded &&
                abs(hit.m_normal.AngleSafeDeg(m_sphereCastsAxisDirectionPose)) > m_maxGroundedAngleDegrees)
            {
                steepNormals.push_back(hit);
                // AZ_Printf("First Person Controller Component", "Steep Angle = %.10f",
                return true;
            }

            if (groundedGroundCloseOrGroundCloseCoyoteTime == grounded)
                m_groundHits.push_back(hit);
            else if (groundedGroundCloseOrGroundCloseCoyoteTime == groundClose)
                m_groundCloseHits.push_back(hit);
            else if (groundedGroundCloseOrGroundCloseCoyoteTime == coyoteTimeGroundClose)
                m_groundCloseCoyoteTimeHits.push_back(hit);

            return false;
        };

        AzPhysics::ShapeCastRequest request;
        if (!m_networkFPCEnabled)
        {
            request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
                m_capsuleRadius * (1.f + m_groundSphereCastsRadiusPercentageIncrease / 100.f),
                sphereCastPose,
                sphereCastDirection,
                m_groundCloseSphereCastOffset,
                AzPhysics::SceneQuery::QueryType::StaticAndDynamic,
                m_groundedCollisionGroup,
                selfChildEntityCheck);
        }
        else
        {
            request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
                m_capsuleRadius * (1.f + m_groundSphereCastsRadiusPercentageIncrease / 100.f),
                sphereCastPose,
                sphereCastDirection,
                m_groundCloseSphereCastOffset + m_groundedExtraOffsetMultiplayerDynamic,
                AzPhysics::SceneQuery::QueryType::StaticAndDynamic,
                m_groundedCollisionGroup,
                selfChildEntityCheck);
        }

        request.m_reportMultipleHits = true;
        AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
        AzPhysics::SceneQueryHits hits = sceneInterface->QueryScene(sceneHandle, &request);

        // Filter the ground close hits
        m_groundCloseHits.clear();
        AZStd::erase_if(hits.m_hits, slopeEntityCheck);
        m_groundClose = hits ? true : false;

        if (m_scriptSetGroundCloseTick)
        {
            m_groundClose = m_scriptGroundClose;
            m_scriptSetGroundCloseTick = false;
        }

        // Filter the ground hits
        groundedGroundCloseOrGroundCloseCoyoteTime = grounded;
        m_groundHits.clear();
        AZStd::erase_if(hits.m_hits, slopeEntityCheck);
        m_grounded = hits ? true : false;

        m_groundHitEntityIds.clear();
        if (m_grounded)
            for (AzPhysics::SceneQueryHit hit : m_groundHits)
                m_groundHitEntityIds.push_back(hit.m_entityId);

        bool normalsSumNotSteep = false;

        // Check to see if the sum of the steep angles is less than or equal to m_maxGroundedAngleDegrees
        if (!m_grounded && steepNormals.size() > 1)
        {
            AZ::Vector3 sumNormals = AZ::Vector3::CreateZero();
            for (AzPhysics::SceneQueryHit normal : steepNormals)
                sumNormals += normal.m_normal;

            // AZ_Printf("First Person Controller Component", "Sum of Steep Angles = %.10f",
            // sumNormals.AngleSafeDeg(m_sphereCastsAxisDirectionPose));
            if (abs(sumNormals.AngleSafeDeg(m_sphereCastsAxisDirectionPose)) <= m_maxGroundedAngleDegrees)
            {
                normalsSumNotSteep = true;
                m_grounded = true;
            }
        }

        if (normalsSumNotSteep)
            for (AzPhysics::SceneQueryHit normal : steepNormals)
                m_groundHits.push_back(normal);

        steepNormals.clear();

        if (m_scriptSetGroundTick)
        {
            m_grounded = m_scriptGrounded;
            m_scriptSetGroundTick = false;
        }

        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
        {
#ifdef NETWORKFPC
            m_networkFPCControllerObject->SetIsGrounded(m_grounded);
            m_grounded = m_networkFPCControllerObject->GetIsGrounded();
#endif
        }

        // Accumulate airtime if the character isn't grounded, otherwise set it to zero
        // Set m_ungroundedDueToJump to false when the character is grounded
        if (m_grounded)
            m_airTime = 0.f;
        else
            m_airTime += deltaTime;

        // Logic for handling ground close detection for Coyote Time application (e.g. moving down from a shallow to a steeper incline)
        if (m_coyoteTime > 0.f)
        {
            // When the radius percentage increase is set to less than or equal to -100% then use a raycast instead
            static constexpr float NoRadiusUseRacast = -100.f;
            if (m_groundCloseCoyoteTimeRadiusPercentageIncrease > NoRadiusUseRacast)
            {
                request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
                    m_capsuleRadius * (1.f + m_groundCloseCoyoteTimeRadiusPercentageIncrease / 100.f),
                    sphereCastPose,
                    sphereCastDirection,
                    m_groundCloseCoyoteTimeOffset,
                    AzPhysics::SceneQuery::QueryType::StaticAndDynamic,
                    m_groundedCollisionGroup,
                    selfChildEntityCheck);
            }
            else
            {
                AzPhysics::RayCastRequest rayRequest;
                rayRequest.m_start = sphereCastPose.GetTranslation();
                rayRequest.m_direction = sphereCastDirection;
                rayRequest.m_distance = m_groundCloseCoyoteTimeOffset;
                rayRequest.m_queryType = AzPhysics::SceneQuery::QueryType::StaticAndDynamic;
                rayRequest.m_collisionGroup = m_groundedCollisionGroup;
                rayRequest.m_reportMultipleHits = true;
                rayRequest.m_filterCallback = selfChildEntityCheck;
                hits = sceneInterface->QueryScene(sceneHandle, &rayRequest);
            }

            request.m_reportMultipleHits = true;
            hits = sceneInterface->QueryScene(sceneHandle, &request);

            // Filter the ground close coyote time hits
            groundedGroundCloseOrGroundCloseCoyoteTime = coyoteTimeGroundClose;
            m_groundCloseCoyoteTimeHits.clear();
            AZStd::erase_if(hits.m_hits, slopeEntityCheck);
            m_groundCloseCoyoteTime = hits ? true : false;
        }

        // Trigger an event notification if the player hits the ground, is about to hit the ground,
        // or just left the ground (via jumping or otherwise)
        if (!m_prevNTicksGrounded.front() && m_grounded)
        {
            m_ungroundedDueToJump = false;
            if (m_velocityZPosDirection == AZ::Vector3::CreateAxisZ())
                m_fellDistance = GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetZ() - m_fellFromHeight;
            else
                m_fellDistance =
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetProjected(m_velocityZPosDirection).GetLength() -
                    m_fellFromHeight;
            const float fellVelocity = m_sphereCastsAxisDirectionPose.Dot(m_targetVelocity);
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnGroundHit, fellVelocity);
        }
        else if (m_prevNTicksGrounded.front() && !m_grounded)
            FirstPersonControllerComponentNotificationBus::Event(GetEntityId(), &FirstPersonControllerComponentNotifications::OnUngrounded);

        if (!prevGroundClose && m_groundClose)
        {
            if (m_velocityZPosDirection == AZ::Vector3::CreateAxisZ())
                m_soonFellDistance = GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetZ() - m_fellFromHeight;
            else
                m_soonFellDistance =
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetProjected(m_velocityZPosDirection).GetLength() -
                    m_fellFromHeight;
            const float soonFellVelocity = m_sphereCastsAxisDirectionPose.Dot(m_targetVelocity);
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnGroundSoonHit, soonFellVelocity);
        }
    }

    void FirstPersonControllerComponent::UpdateJumpMaxHoldTime()
    {
        // Calculate the amount of time that the jump key can be held based on m_jumpHoldDistance
        // divided by the average of the initial jump velocity and the velocity at the transition point
        const float jumpVelocityHoldDistanceSquared =
            m_jumpInitialVelocity * m_jumpInitialVelocity + 2.f * m_gravity * m_jumpHeldGravityFactor * m_jumpHoldDistance;
        // If the initial velocity is large enough such that the apogee can be reached outside of the jump hold distance
        // then compute how long the jump key is held while still inside the jump hold distance
        if (jumpVelocityHoldDistanceSquared >= 0.f)
            m_jumpMaxHoldTime = m_jumpHoldDistance / ((m_jumpInitialVelocity + sqrt(jumpVelocityHoldDistanceSquared)) / 2.f);
        // Otherwise the apogee will be reached inside m_jumpHoldDistance
        // and the jump time needs to computed accordingly
        else
        {
            AZ_Warning("First Person Controller Component", false, "Jump Hold Distance is higher than the max apogee of the jump.");
            m_jumpMaxHoldTime = abs(m_jumpInitialVelocity / (m_gravity * m_jumpHeldGravityFactor));
        }
    }

    void FirstPersonControllerComponent::UpdateVelocityZ(const float deltaTime)
    {
        // Create a shapecast sphere that will be used to detect whether there is an obstruction
        // above the players head, and prevent them from fully standing up if there is
        auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();

        AZ::Transform sphereCastPose = AZ::Transform::CreateIdentity();

        // Move the sphere to the location of the character and apply the Z offset
        sphereCastPose.SetTranslation(
            GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
            AZ::Vector3::CreateAxisZ(m_capsuleCurrentHeight - m_capsuleRadius));

        AZ::Vector3 sphereCastDirection = AZ::Vector3::CreateAxisZ();

        // Adjust the pose and direction of the sphere cast based on m_sphereCastsAxisDirectionPose
        if (m_sphereCastsAxisDirectionPose != AZ::Vector3::CreateAxisZ())
        {
            sphereCastDirection = m_sphereCastsAxisDirectionPose;
            if (m_sphereCastsAxisDirectionPose.GetZ() >= 0.f)
                sphereCastPose.SetTranslation(
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                    AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(), m_sphereCastsAxisDirectionPose)
                        .TransformVector(AZ::Vector3::CreateAxisZ(m_capsuleCurrentHeight - m_capsuleRadius)));
            else
                sphereCastPose.SetTranslation(
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation() +
                    AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(-1.f), m_sphereCastsAxisDirectionPose)
                        .TransformVector(-AZ::Vector3::CreateAxisZ(m_capsuleCurrentHeight - m_capsuleRadius)));
        }

        AzPhysics::ShapeCastRequest request = AzPhysics::ShapeCastRequestHelpers::CreateSphereCastRequest(
            m_capsuleRadius,
            sphereCastPose,
            sphereCastDirection,
            m_jumpHeadSphereCastOffset,
            AzPhysics::SceneQuery::QueryType::StaticAndDynamic,
            m_headCollisionGroup,
            [this](const AzPhysics::SimulatedBody* body, [[maybe_unused]] const Physics::Shape* shape)
            {
                const AZ::EntityId bodyId = body->GetEntityId();
                if (bodyId == GetEntityId())
                    return AzPhysics::SceneQuery::QueryHitType::None;

                for (AZ::EntityId id : m_children)
                {
                    if (bodyId == id)
                        return AzPhysics::SceneQuery::QueryHitType::None;
                }

                if (m_jumpHeadIgnoreDynamicRigidBodies)
                {
                    // Check to see if the entity hit is dynamic
                    AzPhysics::RigidBody* bodyHit = NULL;
                    Physics::RigidBodyRequestBus::EventResult(bodyHit, bodyId, &Physics::RigidBodyRequests::GetRigidBody);

                    // Static Rigid Bodies are not connected to the RigidBodyRequestBus and therefore
                    // do not have a handler for it
                    if (bodyHit != NULL && !bodyHit->IsKinematic())
                        return AzPhysics::SceneQuery::QueryHitType::None;
                }

                return AzPhysics::SceneQuery::QueryHitType::Touch;
            });

        request.m_reportMultipleHits = true;

        AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
        AzPhysics::SceneQueryHits hits = sceneInterface->QueryScene(sceneHandle, &request);

        m_headHit = hits ? true : false;

        m_headHitEntityIds.clear();
        if (m_headHit)
            for (AzPhysics::SceneQueryHit hit : hits.m_hits)
                m_headHitEntityIds.push_back(hit.m_entityId);

        if (m_headHit && !m_grounded && m_applyVelocityZ >= 0.f)
            FirstPersonControllerComponentNotificationBus::Event(GetEntityId(), &FirstPersonControllerComponentNotifications::OnHeadHit);

        if (m_gravityPrevented[0] && m_gravityPrevented[1])
        {
            m_applyVelocityZ = m_correctedVelocityZ;
            m_gravityPrevented[0] = false;
            m_gravityPrevented[1] = false;
            m_grounded = true;
            m_groundClose = true;
            if (m_jumpAllowedWhenGravityPrevented)
                m_jumpHeld = false;
        }

        const float prevApplyVelocityZ = m_applyVelocityZ;

        bool initialJump = false;

        // Used in NetworkFPC
        m_onFirstJump = false;

        // Flag for when coyote time without gravity applied is active
        m_coyoteTimeNoGravityActive = false;

        if ((m_grounded ||
             (m_airTime < m_coyoteTime && !m_ungroundedDueToJump && !m_applyGravityDuringCoyoteTime && !m_groundCloseCoyoteTime) ||
             m_jumpCoyoteGravityPending) &&
            m_jumpReqRepress && m_applyVelocityZ <= 0.f)
        {
            if ((m_jumpValue || m_scriptJump || m_crouchJumpPending || m_jumpCoyoteGravityPending) && !m_jumpHeld && !m_headHit)
            {
                if (!m_standing)
                {
                    if (m_crouchJumpCausesStanding)
                    {
                        m_crouching = false;
                        if (m_crouchPendJumps && m_crouchEnableToggle && !m_crouchJumpPending)
                        {
                            FirstPersonControllerComponentNotificationBus::Event(
                                GetEntityId(), &FirstPersonControllerComponentNotifications::OnStoodUpFromJump);
                            m_crouchJumpPending = true;
                        }
                    }
                    if (!m_jumpWhileCrouched)
                        return;
                }
                m_crouchJumpPending = false;
                initialJump = true;
                m_jumpHeld = true;
                m_jumpReqRepress = false;
                m_ungroundedDueToJump = true;
                if (m_jumpCoyoteGravityPending)
                {
                    m_applyVelocityZ = 0.f;
                    m_nextLikelyApplyVelocityZ = 0.f;
                    m_jumpCoyoteGravityPending = false;
                }
                m_onFirstJump = true;
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnFirstJump);
            }
            else
            {
                // When coyote time is active without gravity applied set the flag accordingly
                if (!m_grounded && m_airTime < m_coyoteTime && !m_applyGravityDuringCoyoteTime)
                    m_coyoteTimeNoGravityActive = true;

                m_applyVelocityZ = 0.f;
                m_nextLikelyApplyVelocityZ = 0.f;
                m_applyVelocityZCurrentDelta = 0.f;
                m_jumpTimer = 0.f;

                if (m_jumpValue == 0.f && m_jumpHeld)
                    m_jumpHeld = false;

                if (m_doubleJumpEnabled && m_onFinalJump)
                    m_onFinalJump = false;
            }
        }
        else if ((m_jumpTimer + deltaTime / 2.f) < m_jumpMaxHoldTime && m_applyVelocityZ > 0.f && m_jumpHeld && !m_jumpReqRepress)
        {
            if (m_jumpValue == 0.f)
            {
                m_jumpHeld = false;
                m_jumpTimer = 0.f;
                m_applyVelocityZCurrentDelta = m_gravity * deltaTime;
            }
            else
            {
                m_jumpTimer += deltaTime;
                m_applyVelocityZCurrentDelta = m_gravity * m_jumpHeldGravityFactor * deltaTime;
            }
        }
        else
        {
            if (m_jumpRepressHoldCausesJump && !m_jumpHeldKeepsJumping)
            {
                if (!m_jumpReqRepress)
                    m_jumpReqRepress = true;

                if (m_jumpTimer != 0.f)
                    m_jumpTimer = 0.f;
            }
            else if (m_jumpHeldKeepsJumping)
            {
                if (!m_jumpReqRepress)
                    m_jumpReqRepress = true;

                if (m_jumpHeld)
                    m_jumpHeld = false;

                if (m_jumpTimer != 0.f)
                    m_jumpTimer = 0.f;
            }
            else
            {
                if (!m_jumpReqRepress && m_grounded && m_jumpValue == 0.f)
                {
                    m_jumpReqRepress = true;

                    if (m_jumpTimer != 0.f)
                        m_jumpTimer = 0.f;
                }
                else
                    m_jumpTimer = m_jumpMaxHoldTime;
            }

            if (m_applyVelocityZ <= 0.f)
                m_applyVelocityZCurrentDelta = m_gravity * m_jumpFallingGravityFactor * deltaTime;
            else
                m_applyVelocityZCurrentDelta = m_gravity * deltaTime;

            if (m_jumpHeld && m_jumpValue == 0.f)
                m_jumpHeld = false;

            if (m_doubleJumpEnabled && !m_onFinalJump && !m_jumpHeld && m_jumpValue != 0.f)
            {
                if (!m_standing)
                {
                    if (m_crouchJumpCausesStanding)
                        m_crouching = false;
                    return;
                }
                m_applyVelocityZ = m_jumpSecondInitialVelocity + m_gravity * m_jumpHeldGravityFactor * deltaTime;
                m_applyVelocityZCurrentDelta = -m_gravity * deltaTime;
                m_onFinalJump = true;
                m_jumpHeld = true;
                FirstPersonControllerComponentNotificationBus::Event(
                    GetEntityId(), &FirstPersonControllerComponentNotifications::OnFinalJump);
            }

            if (m_airTime < m_coyoteTime && !m_ungroundedDueToJump && m_applyGravityDuringCoyoteTime && m_jumpValue)
                m_jumpCoyoteGravityPending = true;
        }

        // Accumulate the change in Z velocity
        if (!initialJump)
        {
            m_applyVelocityZ += m_applyVelocityZCurrentDelta;
            m_nextLikelyApplyVelocityZ = m_applyVelocityZ + m_applyVelocityZCurrentDelta;
        }
        else
        {
            m_applyVelocityZ = m_jumpInitialVelocity + m_gravity * m_jumpHeldGravityFactor * deltaTime;
            m_applyVelocityZCurrentDelta = m_gravity * m_jumpHeldGravityFactor * deltaTime;
            m_nextLikelyApplyVelocityZ = m_applyVelocityZ + m_applyVelocityZCurrentDelta;
        }

        if (m_headHit && m_applyVelocityZ > 0.f && m_headHitSetsApogee)
        {
            m_applyVelocityZ = m_applyVelocityZCurrentDelta = 0.f;
            m_nextLikelyApplyVelocityZ = m_gravity * deltaTime;
        }

        // Account for the case where the PhysX Character Gameplay component's gravity is used instead
        if (m_gravity == 0.f && m_grounded)
        {
            AZ::Vector3 currentVelocity = AZ::Vector3::CreateZero();
            Physics::CharacterRequestBus::EventResult(currentVelocity, GetEntityId(), &Physics::CharacterRequestBus::Events::GetVelocity);

            // Reorient the applied "Z" velocity to the true Z axis
            if (m_velocityZPosDirection != AZ::Vector3::CreateAxisZ())
            {
                if (m_velocityZPosDirection.GetZ() >= 0.f)
                    currentVelocity = AZ::Quaternion::CreateShortestArc(m_velocityZPosDirection, AZ::Vector3::CreateAxisZ())
                                          .TransformVector(currentVelocity);
                else
                    currentVelocity = AZ::Quaternion::CreateShortestArc(m_velocityZPosDirection, AZ::Vector3::CreateAxisZ(-1.f))
                                          .TransformVector(-currentVelocity);
            }

            if (currentVelocity.GetZ() < 0.f)
                m_applyVelocityZ = m_nextLikelyApplyVelocityZ = m_applyVelocityZCurrentDelta = 0.f;
        }

        if (prevApplyVelocityZ > 0.f && m_applyVelocityZ <= 0.f)
        {
            if (m_velocityZPosDirection == AZ::Vector3::CreateAxisZ())
                m_fellFromHeight = GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetZ();
            else
                m_fellFromHeight =
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetProjected(m_velocityZPosDirection).GetLength();
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnJumpApogeeReached);
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnStartedFalling);
        }
        else if (prevApplyVelocityZ == 0.f && m_applyVelocityZ < 0.f)
        {
            if (m_velocityZPosDirection == AZ::Vector3::CreateAxisZ())
                m_fellFromHeight = GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetZ();
            else
                m_fellFromHeight =
                    GetEntity()->GetTransform()->GetWorldTM().GetTranslation().GetProjected(m_velocityZPosDirection).GetLength();
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnStartedFalling);
        }

        // Debug print statements to observe the jump mechanic
        // AZ::Vector3 pos = GetEntity()->GetTransform()->GetWorldTM().GetTranslation();
        // AZ_Printf("First Person Controller Component", "Z Translation = %.10f", pos.GetZ());
        // AZ_Printf("First Person Controller Component", "m_applyVelocityZCurrentDelta = %.10f", m_applyVelocityZCurrentDelta);
        // AZ_Printf("First Person Controller Component", "m_applyVelocityZ = %.10f", m_applyVelocityZ);
        // AZ_Printf("First Person Controller Component", "m_grounded = %s", m_grounded ? "true" : "false");
        // AZ_Printf("First Person Controller Component", "m_jumpTimer = %.10f", m_jumpTimer);
        // AZ_Printf("First Person Controller Component", "deltaTime = %.10f", deltaTime);
        // AZ_Printf("First Person Controller Component", "m_jumpMaxHoldTime = %.10f", m_jumpMaxHoldTime);
        // AZ_Printf("First Person Controller Component", "m_jumpHoldDistance = %.10f", m_jumpHoldDistance);
        // AZ_Printf("First Person Controller Component", "dvz/dt = %.10f", (m_applyVelocityZ - prevApplyVelocityZ)/deltaTime);
        // AZ_Printf("First Person Controller Component","");
    }

    void FirstPersonControllerComponent::ProcessLinearImpulse(const float deltaTime)
    {
        // Only apply impulses if it's enabled, allow any residual velocity from a previous impulse to decay
        if (!m_enableImpulses)
        {
            m_linearImpulse = AZ::Vector3::CreateZero();
            if (m_velocityFromImpulse.IsZero())
                return;
        }

        if (m_impulseDecelUsesFriction && !m_groundHits.empty())
            m_impulseConstantDecel = -1.f * m_gravity * GetSceneQueryHitDynamicFriction(m_groundHits.front());
        else if (m_groundHits.empty())
            m_impulseConstantDecel = 0.f;

        // Convert the linear impulse to a velocity based on the character's mass and accumulate it
        const AZ::Vector3 impulseVelocity = m_linearImpulse / m_characterMass;
        m_velocityFromImpulse += impulseVelocity;

        // When using a constant deceleration, calculate a new total lerp time when an impulse is applied or when the deceleration changes
        if (!impulseVelocity.IsZero() || m_impulsePrevConstantDecel != m_impulseConstantDecel)
        {
            m_initVelocityFromImpulse = m_velocityFromImpulse;
            m_impulseTotalLerpTime = AZ::Vector2(m_initVelocityFromImpulse).GetLength() / m_impulseConstantDecel;
            m_impulseLerpTime = 0.f;
            m_impulsePrevConstantDecel = m_impulseConstantDecel;
        }

        // Decelerate using the linear damping value
        if (m_impulseLinearDamp != 0.f)
        {
            // This follows a first-order homogeneous linear recurrence relation, similar to Stokes' Law
            m_velocityFromImpulse *= (1 - m_impulseLinearDamp * deltaTime);
            if (m_impulseConstantDecel != 0.f)
            {
                m_initVelocityFromImpulse = m_velocityFromImpulse;
                m_impulseTotalLerpTime = AZ::Vector2(m_initVelocityFromImpulse).GetLength() / m_impulseConstantDecel;
                m_impulseLerpTime = 0.f;
                m_impulsePrevConstantDecel = m_impulseConstantDecel;
            }
        }

        // Predict the next velocity by simulating the rest of this frame and the top of the next frame
        m_nextLikelyVelocityFromImpulse = m_velocityFromImpulse;
        if (m_impulseConstantDecel != 0.f && m_impulseTotalLerpTime > 0.f)
        {
            const float nextLerpTime = AZ::GetMin((m_impulseLerpTime + deltaTime), m_impulseTotalLerpTime);
            m_nextLikelyVelocityFromImpulse =
                m_initVelocityFromImpulse.Lerp(AZ::Vector3::CreateZero(), nextLerpTime / m_impulseTotalLerpTime);
        }
        if (m_impulseLinearDamp != 0.f)
            m_nextLikelyVelocityFromImpulse *= (1 - m_impulseLinearDamp * deltaTime);

        // Calculate the time scale to prevent distance overshoot when the impulse ends mid-frame
        float deltaTimeRatio = 1.0f;
        if (m_impulseConstantDecel != 0.f && m_impulseTotalLerpTime > 0.f && (m_impulseLerpTime + deltaTime) > m_impulseTotalLerpTime)
            deltaTimeRatio = (m_impulseTotalLerpTime - m_impulseLerpTime) / deltaTime;

        // Predict next frame's time scale to prevent nextLikelyVelocity overshoot prediction errors
        float nextTimeScale = 1.0f;
        if (m_impulseConstantDecel != 0.f)
        {
            const float nextTotalLerpTime = m_impulseLinearDamp != 0.f
                ? AZ::Vector2(m_nextLikelyVelocityFromImpulse).GetLength() / m_impulseConstantDecel
                : m_impulseTotalLerpTime;
            const float nextLerpTime = m_impulseLinearDamp != 0.f ? 0.f : (m_impulseLerpTime + deltaTime);
            if (nextTotalLerpTime > 0.f && (nextLerpTime + deltaTime) > nextTotalLerpTime)
                nextTimeScale = deltaTime > 0.f ? (nextTotalLerpTime - nextLerpTime) / deltaTime : 0.f;
        }

        // Apply the velocity from the impulse
        m_applyVelocityXYFromImpulse = AZ::Vector2(m_velocityFromImpulse) * deltaTimeRatio;
        m_nextLikelyApplyVelocityXYFromImpulse = AZ::Vector2(m_nextLikelyVelocityFromImpulse) * nextTimeScale;
        m_applyVelocityZ += m_velocityFromImpulse.GetZ() * deltaTimeRatio;
        m_nextLikelyApplyVelocityZ += m_nextLikelyVelocityFromImpulse.GetZ() * nextTimeScale;

        // Accumulate the deltaTime
        m_impulseLerpTime += deltaTime;

        // If the total lerp time is zero or the lerp time has reached the total lerp time then do not continue adding velocity
        if (m_impulseConstantDecel != 0.f && (m_impulseTotalLerpTime == 0.f || m_impulseLerpTime >= m_impulseTotalLerpTime))
        {
            m_impulseLerpTime = m_impulseTotalLerpTime;
            m_initVelocityFromImpulse = AZ::Vector3::CreateZero();
            m_velocityFromImpulse = AZ::Vector3::CreateZero();
            m_linearImpulse = AZ::Vector3::CreateZero();
            return;
        }
        // Set the applied velocity based on the time that was calculated for it to reach zero
        else if (m_impulseConstantDecel != 0.f)
            m_velocityFromImpulse = m_initVelocityFromImpulse.Lerp(AZ::Vector3::CreateZero(), m_impulseLerpTime / m_impulseTotalLerpTime);

        // Set the Z component of the velocity from the impulse to zero after it's applied
        m_velocityFromImpulse.SetZ(0.f);
        m_nextLikelyVelocityFromImpulse.SetZ(0.f);

        // Zero the impulse vector since it's been applied for this update
        m_linearImpulse = AZ::Vector3::CreateZero();
    }

    void FirstPersonControllerComponent::ProcessCharacterHits(const float deltaTime)
    {
        if (!m_enableCharacterHits)
            return;

        // Create a capsule cast that will be used to detect when the character is hit
        auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();

        // Follow the character's transform
        AZ::Transform capsulePose = AZ::Transform::CreateIdentity();

        // Set the pose rotation based on the angle between the X axis and the m_sphereCastsAxisDirectionPose,
        // this was experimentally found to be necessary to get the capsule orientation correct
        capsulePose.SetRotation(AZ::Quaternion::CreateFromEulerRadiansXYZ(
            GetVectorAnglesBetweenVectorsRadians(AZ::Vector3::CreateAxisX(), m_sphereCastsAxisDirectionPose)));

        // Set the translation and shift the capsule based on the character's capsule height
        capsulePose.SetTranslation(
            GetEntity()->GetTransform()->GetWorldTM().GetTranslation() + m_sphereCastsAxisDirectionPose * (m_capsuleCurrentHeight / 2.f));

        // Disregard intersections with the character's collider and its child entities
        auto selfChildEntityCheck = [this](const AzPhysics::SimulatedBody* body, [[maybe_unused]] const Physics::Shape* shape)
        {
            const AZ::EntityId bodyId = body->GetEntityId();
            if (bodyId == GetEntityId())
                return AzPhysics::SceneQuery::QueryHitType::None;

            for (AZ::EntityId id : m_children)
            {
                if (bodyId == id)
                    return AzPhysics::SceneQuery::QueryHitType::None;
            }

            return AzPhysics::SceneQuery::QueryHitType::Touch;
        };

        AzPhysics::ShapeCastRequest request = !m_targetVelocity.IsZero() || !m_physicsReportedVelocity.IsZero()
            ? AzPhysics::ShapeCastRequestHelpers::CreateCapsuleCastRequest(
                  m_capsuleRadius * (1.f + m_hitRadiusPercentageIncrease / 100.f),
                  m_capsuleCurrentHeight * (1.f + m_hitHeightPercentageIncrease / 100.f),
                  capsulePose,
                  m_nextLikelyTargetVelocity + m_physicsReportedVelocity,
                  ((m_nextLikelyTargetVelocity + m_physicsReportedVelocity) / 2.f * deltaTime).GetLength() +
                      m_capsuleRadius * m_hitExtraProjectionPercentage / 100.f,
                  m_characterHitBy,
                  m_characterHitCollisionGroup,
                  selfChildEntityCheck)
            : AzPhysics::ShapeCastRequestHelpers::CreateCapsuleCastRequest(
                  m_capsuleRadius * (1.f + m_hitRadiusPercentageIncreaseWhileIdle / 100.f),
                  m_capsuleCurrentHeight * (1.f + m_hitHeightPercentageIncrease / 100.f),
                  capsulePose,
                  AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(AZ::Vector3::CreateAxisY()),
                  0.001f,
                  m_characterHitBy,
                  m_characterHitCollisionGroup,
                  selfChildEntityCheck);

        request.m_reportMultipleHits = true;

        AzPhysics::SceneHandle sceneHandle = sceneInterface->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName);
        AzPhysics::SceneQueryHits hits = sceneInterface->QueryScene(sceneHandle, &request);

        m_characterHitEntityIds.clear();
        for (AzPhysics::SceneQueryHit hit : hits.m_hits)
            m_characterHitEntityIds.push_back(hit.m_entityId);

        m_characterHits = hits.m_hits;

        if (!m_characterHits.empty())
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnCharacterShapecastHitSomething, m_characterHits);
    }

    // TiltVectorXCrossY will rotate any Vector2 such that the cross product of its components becomes aligned
    // with the Vector3 that's provided. This is intentionally done without any rotation about the Z axis.
    AZ::Vector3 FirstPersonControllerComponent::TiltVectorXCrossY(const AZ::Vector2& vXY, const AZ::Vector3& newXCrossYDirection)
    {
        const AZ::Vector3 untilted = AZ::Vector3(vXY);
        if (newXCrossYDirection.IsZero() || newXCrossYDirection.IsClose(AZ::Vector3::CreateAxisZ()))
            return untilted;

        const AZ::Vector3 normal = newXCrossYDirection.GetNormalizedSafe();
        const AZ::Quaternion tilt = AZ::Quaternion::CreateShortestArc(AZ::Vector3::CreateAxisZ(), normal);

        return tilt.TransformVector(untilted);
    }

    void FirstPersonControllerComponent::GetNetworkFPCProperties()
    {
        if (m_networkFPCControllerObject != nullptr)
        {
#ifdef NETWORKFPC
            if (m_isServer || m_isHost)
            {
                if (m_networkFPCControllerObject->GetPlayerStringNetEntityIds() != m_playerStringNetEntityIds)
                    m_networkFPCControllerObject->SetPlayerStringNetEntityIds(m_playerStringNetEntityIds);
                if (m_networkFPCControllerObject->GetBotStringNetEntityIds() != m_botStringNetEntityIds)
                    m_networkFPCControllerObject->SetBotStringNetEntityIds(m_botStringNetEntityIds);
            }
            else
            {
                m_playerStringNetEntityIds = m_networkFPCControllerObject->GetPlayerStringNetEntityIds();
                m_botStringNetEntityIds = m_networkFPCControllerObject->GetBotStringNetEntityIds();
            }
            const bool crouching = m_networkFPCControllerObject->GetIsCrouching();
            if (m_crouching != crouching)
            {
                m_crouching = crouching;
                if (m_crouching)
                    m_crouchingDownMove = true;
                else
                    m_standingUpMove = true;
            }
            const bool standingUpMove = m_networkFPCControllerObject->GetIsStandingUpMove();
            const bool crouchingDownMove = m_networkFPCControllerObject->GetIsCrouchingDownMove();
            if (!m_standing && !m_crouching && !m_crouched && !standingUpMove && !crouchingDownMove)
                m_standingUpMove = true;

            m_speed = m_networkFPCControllerObject->GetTopWalkSpeed();
            m_staminaPercentage = m_networkFPCControllerObject->GetStaminaPercentage();
            m_sprintHeldDuration = m_sprintMaxTime - m_sprintMaxTime * m_staminaPercentage / 100.f;
            m_sprintRegenRate = m_networkFPCControllerObject->GetSprintRegenRate();
            m_sprintMaxTime = m_networkFPCControllerObject->GetSprintMaxTime();
            m_sprintTotalCooldownTime = m_networkFPCControllerObject->GetSprintTotalCooldownTime();
            m_sprintCooldownTimer = m_networkFPCControllerObject->GetSprintCooldownTimer();
            m_jumpInitialVelocity = m_networkFPCControllerObject->GetJumpInitialVelocity();
            m_lookRotationDelta = m_networkFPCControllerObject->GetLookRotationDelta();
            m_cameraPitch = m_networkFPCControllerObject->GetHeadPitch();
            m_velocityFromImpulse = m_networkFPCControllerObject->GetVelocityFromImpulse();
            m_correctedVelocityXY = m_networkFPCControllerObject->GetCorrectedVelocityXY();
            m_applyVelocityXY = m_networkFPCControllerObject->GetApplyVelocityXY();
            m_applyVelocityZ = m_networkFPCControllerObject->GetApplyVelocityZ();
#endif
        }
    }

    void FirstPersonControllerComponent::SetNetworkFPCProperties() const
    {
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
        {
            m_networkFPCControllerObject->SetTopWalkSpeed(m_speed);
            m_networkFPCControllerObject->SetIsSprinting(GetSprinting());
            m_networkFPCControllerObject->SetStaminaPercentage(m_staminaPercentage);
            m_networkFPCControllerObject->SetSprintRegenRate(m_sprintRegenRate);
            m_networkFPCControllerObject->SetSprintMaxTime(m_sprintMaxTime);
            m_networkFPCControllerObject->SetSprintTotalCooldownTime(m_sprintTotalCooldownTime);
            m_networkFPCControllerObject->SetSprintCooldownTimer(m_sprintCooldownTimer);
            m_networkFPCControllerObject->SetJumpInitialVelocity(m_jumpInitialVelocity);
            m_networkFPCControllerObject->SetIsCrouchingDownMove(m_crouchingDownMove);
            m_networkFPCControllerObject->SetIsStandingUpMove(m_standingUpMove);
            m_networkFPCControllerObject->SetIsCrouching(m_crouching);
            m_networkFPCControllerObject->SetIsJumpStarting(m_onFirstJump || m_onFinalJump);
            m_networkFPCControllerObject->SetIsFalling(!m_groundClose && (m_applyVelocityZ < 0.f));
            m_networkFPCControllerObject->SetIsLanding(m_groundClose && (m_applyVelocityZ <= 0.f));
            m_networkFPCControllerObject->SetLookRotationDelta(m_lookRotationDelta);
            m_networkFPCControllerObject->SetVelocityFromImpulse(m_velocityFromImpulse);
            m_networkFPCControllerObject->SetCorrectedVelocityXY(m_correctedVelocityXY);
            m_networkFPCControllerObject->SetApplyVelocityXY(m_applyVelocityXY);
            m_networkFPCControllerObject->SetApplyVelocityZ(m_applyVelocityZ);
            if (m_isServer || m_isHost)
            {
                if (m_reacquirePlayerBotStringNetEntityIds)
                {
                    GetPlayerStringNetEntityIdsOnServer();
                    GetBotStringNetEntityIdsOnServer();
                    m_reacquirePlayerBotStringNetEntityIds = false;
                }
                m_networkFPCControllerObject->SetPlayerStringNetEntityIds(m_playerStringNetEntityIds);
                m_networkFPCControllerObject->SetBotStringNetEntityIds(m_botStringNetEntityIds);
            }
        }
        else if (m_networkFPCBotAnimationControllerObject != nullptr)
        {
            m_networkFPCBotAnimationControllerObject->SetIsSprinting(GetSprinting());
            m_networkFPCBotAnimationControllerObject->SetIsCrouchingDownMove(m_crouchingDownMove);
            m_networkFPCBotAnimationControllerObject->SetIsStandingUpMove(m_standingUpMove);
            m_networkFPCBotAnimationControllerObject->SetIsCrouching(m_crouching);
            m_networkFPCBotAnimationControllerObject->SetIsJumpStarting(m_onFirstJump || m_onFinalJump);
            m_networkFPCBotAnimationControllerObject->SetIsFalling(!m_groundClose && (m_applyVelocityZ < 0.f));
            m_networkFPCBotAnimationControllerObject->SetIsLanding(m_groundClose && (m_applyVelocityZ <= 0.f));
            m_networkFPCBotAnimationControllerObject->SetHeadPitch(m_cameraPitch);
            m_networkFPCBotAnimationControllerObject->SetCorrectedVelocityXY(m_correctedVelocityXY);
        }
#endif
    }

    // Frame tick == 0, physics fixed timestep == 1, network tick == 2
    void FirstPersonControllerComponent::ProcessInput(const float deltaTime, const AZ::u8 tickTimestepNetwork)
    {
        if (tickTimestepNetwork == 2)
        {
            // Get the various NetworkFPC properties, synchronizing with the server
            GetNetworkFPCProperties();
        }

        // Only interpolate the camera to the character on frame ticks
        if (tickTimestepNetwork == 0)
        {
            // Linearly interpolate the camera towards the character each tick. This does not apply when m_cameraInterpolation is false
            // or when the physics timestep is less than or equal to the refresh time (1 / (refresh rate)).
            LerpCameraToCharacter(deltaTime);
        }

        // Only update the rotation on frame ticks and network ticks
        if (tickTimestepNetwork == 0 || tickTimestepNetwork == 2)
        {
            // Update the camera and character rotation
            UpdateRotation(deltaTime, tickTimestepNetwork);
        }

        // Sample the current velocity during physics timesteps when NetworkFPC is enabled
        // and retain this value for use in CheckCharacterMovementObstructed(...).
        // This is done because GetVelocity will return zero during network ticks.
        if (m_networkFPCEnabled && tickTimestepNetwork == 1)
        {
            m_performedPhysicsVelocitySample = true;
            Physics::CharacterRequestBus::EventResult(
                m_physicsReportedVelocity, GetEntityId(), &Physics::CharacterRequestBus::Events::GetVelocity);
            if (!m_physicsReportedVelocity.IsZero())
                m_sampledPhysicsVelocity = m_physicsReportedVelocity;
        }

        // Handle motion on either the physics the frame tick, physics fixed timestep, or the network tick,
        // depending on which is selected and which is currently executing
        if (tickTimestepNetwork == 2 ||
            (tickTimestepNetwork == 1 && m_addVelocityForTimestepVsTick && (!m_networkFPCEnabled || m_isNetBot)) ||
            (tickTimestepNetwork == 0 && !m_addVelocityForTimestepVsTick && !m_networkFPCEnabled))
        {
            // Perform the check to see if the character's movement is obstructed
            CheckCharacterMovementObstructed();

            // Reset the camera to the latest physics translation of the character
            ResetCameraToCharacter();

            // Check if the character is grounded
            CheckGrounded(deltaTime);

            // Perform crouching or standing
            CrouchManager(deltaTime);

            // Update the X&Y velocity
            UpdateVelocityXY(deltaTime);

            // Update the Z velocity
            UpdateVelocityZ(deltaTime);

            // Apply any linear impulses to the character that have been set via the EBus
            ProcessLinearImpulse(deltaTime);

            // Acquire the sum of the normal vectors for the velocity's XY plane if it's set
            AcquireSumOfGroundNormals();

            // Create a temporary addVelocityHeading variable since it will be manipulated (rotated),
            // m_addVelocityHeading isn't manipulated since users of its getter likely expect it to be unaltered
            AZ::Vector3 addVelocityHeading = m_addVelocityHeading;
            // Rotate addVelocityHeading so it's with respect to the character's heading
            if (!addVelocityHeading.IsZero())
                addVelocityHeading = AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(m_addVelocityHeading);

            // Tilt the XY velocity plane based on m_velocityXCrossYDirection
            m_targetVelocity = TiltVectorXCrossY(
                (m_applyVelocityXY + m_applyVelocityXYFromImpulse + AZ::Vector2(m_addVelocityWorld) + AZ::Vector2(addVelocityHeading)),
                m_velocityXCrossYDirection);

            // Start computing the next likely target velocity
            m_nextLikelyTargetVelocity = TiltVectorXCrossY(
                (m_nextLikelyApplyVelocityXY + m_nextLikelyApplyVelocityXYFromImpulse + AZ::Vector2(m_addVelocityWorld) +
                 AZ::Vector2(addVelocityHeading)),
                m_velocityXCrossYDirection);

            // Calculate the walking up incline factor
            ApplyMovingUpInclineXYSpeedFactor();

            // Change the +Z direction based on m_velocityZPosDirection
            m_targetVelocity += (m_applyVelocityZ + m_addVelocityWorld.GetZ() + m_addVelocityHeading.GetZ()) * m_velocityZPosDirection;

            // Add the next likely Z velocity onto the next likely target velocity
            m_nextLikelyTargetVelocity +=
                (m_nextLikelyApplyVelocityZ + m_addVelocityWorld.GetZ() + m_addVelocityHeading.GetZ()) * m_velocityZPosDirection;

            // Detect any shapecast hits on the character
            ProcessCharacterHits(deltaTime);

            // Add velocity on either the network tick, the physics timstep, or the frame tick
            if (tickTimestepNetwork == 2 && m_networkFPCControllerObject != nullptr)
            {
                // Set the NetworkFPC properties, informing the server of the client's latest simulation
                SetNetworkFPCProperties();
#ifdef NETWORKFPC
                m_networkFPCControllerObject->SetDesiredVelocity(m_targetVelocity);
#endif
            }
            else if (m_addVelocityForTimestepVsTick)
            {
                SetNetworkFPCProperties();
                Physics::CharacterRequestBus::Event(
                    GetEntityId(), &Physics::CharacterRequestBus::Events::AddVelocityForPhysicsTimestep, m_targetVelocity);
            }
            else
                Physics::CharacterRequestBus::Event(
                    GetEntityId(), &Physics::CharacterRequestBus::Events::AddVelocityForTick, m_targetVelocity);
        }
    }

    // Request Bus getter and setter methods for use in scripts
    AZ::EntityId FirstPersonControllerComponent::GetCharacterEntityId() const
    {
        return GetEntityId();
    }
    AZ::EntityId FirstPersonControllerComponent::GetActiveCameraEntityId() const
    {
        return m_activeCameraEntity->GetId();
    }
    AZ::Entity* FirstPersonControllerComponent::GetActiveCameraEntityPtr() const
    {
        if (m_activeCameraEntity)
            return m_activeCameraEntity;

        AZ::EntityId activeCameraId;
        Camera::CameraSystemRequestBus::BroadcastResult(activeCameraId, &Camera::CameraSystemRequestBus::Events::GetActiveCamera);
        auto ca = AZ::Interface<AZ::ComponentApplicationRequests>::Get();
        return ca->FindEntity(activeCameraId);
    }
    void FirstPersonControllerComponent::SetCameraEntity(const AZ::EntityId cameraEntityId)
    {
        if (cameraEntityId != m_cameraEntityId)
        {
            AZ::EntityBus::Handler::BusDisconnect();
            m_cameraEntityId = cameraEntityId;
            m_activeCameraEntity = nullptr;

            if (m_cameraEntityId.IsValid())
            {
                AZ::EntityBus::Handler::BusConnect(m_cameraEntityId);
                m_activeCameraEntity = GetEntityPtr(m_cameraEntityId);
                if (m_activeCameraEntity)
                {
                    InitializeCameraTranslation();
                    Camera::CameraRequestBus::Event(m_cameraEntityId, &Camera::CameraRequestBus::Events::MakeActiveView);
                    // AZ_Printf("First Person Controller Component", "Camera entity %s set and activated.",
                    //     m_activeCameraEntity->GetName().empty() ? m_cameraEntityId.ToString().c_str() :
                    //     m_activeCameraEntity->GetName().c_str());
                }
                else
                {
                    AZ_Warning(
                        "First Person Controller Component",
                        false,
                        "New camera entity ID %s is invalid.",
                        m_cameraEntityId.ToString().c_str());
                    m_cameraEntityId = AZ::EntityId();
                }
            }
        }
    }
    bool FirstPersonControllerComponent::GetMakeCameraChildOfCharacter() const
    {
        return m_makeCameraChildOfCharacter;
    }
    void FirstPersonControllerComponent::SetMakeCameraChildOfCharacter(const bool makeCameraChildOfCharacter)
    {
        m_makeCameraChildOfCharacter = makeCameraChildOfCharacter;
        if (m_makeCameraChildOfCharacter && !IsCameraChildOfCharacter())
            AZ::TransformBus::Event(m_cameraEntityId, &AZ::TransformBus::Events::SetParent, GetEntityId());
    }
    bool FirstPersonControllerComponent::GetCameraInterpolation() const
    {
        return m_cameraInterpolation;
    }
    void FirstPersonControllerComponent::SetCameraInterpolation(const bool cameraInterpolation)
    {
        if (m_cameraInterpolation != cameraInterpolation)
        {
            m_cameraInterpolation = cameraInterpolation;
            if (m_activeCameraEntity)
                InitializeCameraTranslation();
        }
    }
    // GetCameraNotInterpolating() is not exposed to the request bus, it's used for the visibility attribute in the editor
    bool FirstPersonControllerComponent::GetCameraNotInterpolating() const
    {
        return !m_cameraInterpolation;
    }
    AZ::Vector2 FirstPersonControllerComponent::GetCameraInterpolationXYOffset() const
    {
        return m_cameraInterpolationXYOffset;
    }
    void FirstPersonControllerComponent::SetCameraInterpolationXYOffset(const AZ::Vector2 cameraInterpolationXYOffset)
    {
        m_cameraInterpolationXYOffset = cameraInterpolationXYOffset;
    }
    bool FirstPersonControllerComponent::GetNetworkFPCKeepCameraAtCharacter() const
    {
        return m_networkFPCKeepCameraAtCharacter;
    }
    void FirstPersonControllerComponent::SetNetworkFPCKeepCameraAtCharacter(const bool networkFPCKeepCameraAtCharacter)
    {
        m_networkFPCKeepCameraAtCharacter = networkFPCKeepCameraAtCharacter;
    }
    void FirstPersonControllerComponent::SetParentChangeDoNotUpdate(const AZ::EntityId& entityId)
    {
        if (entityId.IsValid())
        {
            AZ::Entity* entity = nullptr;
            AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationBus::Events::FindEntity, entityId);
            if (entity)
                AZ::TransformBus::Event(
                    entityId, &AZ::TransformBus::Events::SetOnParentChangedBehavior, AZ::OnParentChangedBehavior::DoNotUpdate);
            else
                AZ_Warning(
                    "First Person Controller Component",
                    false,
                    "Entity ID %s is invalid for SetParentChangeDoNotUpdate.",
                    entityId.ToString().c_str());
        }
    }
    void FirstPersonControllerComponent::SetParentChangeUpdate(const AZ::EntityId& entityId)
    {
        if (entityId.IsValid())
        {
            AZ::Entity* entity = nullptr;
            AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationBus::Events::FindEntity, entityId);
            if (entity)
                AZ::TransformBus::Event(
                    entityId, &AZ::TransformBus::Events::SetOnParentChangedBehavior, AZ::OnParentChangedBehavior::Update);
            else
                AZ_Warning(
                    "First Person Controller Component",
                    false,
                    "Entity ID %s is invalid for SetParentChangeUpdate.",
                    entityId.ToString().c_str());
        }
    }
    AZ::OnParentChangedBehavior FirstPersonControllerComponent::GetParentChangeBehavior(const AZ::EntityId& entityId)
    {
        if (entityId.IsValid())
        {
            AZ::OnParentChangedBehavior behavior = AZ::OnParentChangedBehavior::Update;
            AZ::TransformBus::EventResult(behavior, entityId, &AZ::TransformBus::Events::GetOnParentChangedBehavior);
            return behavior;
        }
        AZ_Warning(
            "First Person Controller Component",
            false,
            "Entity ID %s is invalid for GetParentChangeBehavior.",
            entityId.ToString().c_str());
        return AZ::OnParentChangedBehavior::Update;
    }
    float FirstPersonControllerComponent::GetEyeHeight() const
    {
        return m_eyeHeight;
    }
    void FirstPersonControllerComponent::SetEyeHeight(const float eyeHeight)
    {
        m_eyeHeight = eyeHeight;
    }
    float FirstPersonControllerComponent::GetCameraLocalZTravelDistance() const
    {
        return m_cameraLocalZTravelDistance;
    }
    AZ::TransformInterface* FirstPersonControllerComponent::GetCameraRotationTransform() const
    {
        return m_cameraRotationTransform;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetChildEntityIds() const
    {
        return m_children;
    }
    void FirstPersonControllerComponent::ReacquireCapsuleDimensions()
    {
        PhysX::CharacterControllerRequestBus::EventResult(
            m_capsuleHeight, GetEntityId(), &PhysX::CharacterControllerRequestBus::Events::GetHeight);
        PhysX::CharacterControllerRequestBus::EventResult(
            m_capsuleRadius, GetEntityId(), &PhysX::CharacterControllerRequestBus::Events::GetRadius);

        if (m_crouchDistance > m_capsuleHeight - 2.f * m_capsuleRadius)
            SetCrouchDistance(m_capsuleHeight - 2.f * m_capsuleRadius);

        m_capsuleCurrentHeight = m_capsuleHeight;
    }
    void FirstPersonControllerComponent::ReacquireMaxSlopeAngle()
    {
        Physics::CharacterRequestBus::EventResult(
            m_maxGroundedAngleDegrees, GetEntityId(), &Physics::CharacterRequestBus::Events::GetSlopeLimitDegrees);

        // Set the max grounded angle to be slightly greater than the PhysX Character Controller's
        // maximum slope angle value in the editor
        m_maxGroundedAngleDegrees += 0.01f;

        Physics::CharacterRequestBus::Event(
            GetEntityId(), &Physics::CharacterRequestBus::Events::SetSlopeLimitDegrees, m_maxGroundedAngleDegrees);
    }
    AZStd::string FirstPersonControllerComponent::GetForwardEventName() const
    {
        return m_strForward;
    }
    void FirstPersonControllerComponent::SetForwardEventName(const AZStd::string& strForward)
    {
        m_strForward = strForward;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetForwardScale() const
    {
        return m_forwardScale;
    }
    void FirstPersonControllerComponent::SetForwardScale(const float forwardScale)
    {
        m_forwardScale = forwardScale;
    }
    float FirstPersonControllerComponent::GetForwardInputValue() const
    {
        return m_forwardValue;
    }
    void FirstPersonControllerComponent::SetForwardInputValue(const float forwardValue)
    {
        m_forwardValue = forwardValue;
    }
    AZStd::string FirstPersonControllerComponent::GetBackEventName() const
    {
        return m_strBack;
    }
    void FirstPersonControllerComponent::SetBackEventName(const AZStd::string& strBack)
    {
        m_strBack = strBack;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetBackScale() const
    {
        return m_backScale;
    }
    void FirstPersonControllerComponent::SetBackScale(const float backScale)
    {
        m_backScale = backScale;
    }
    float FirstPersonControllerComponent::GetBackInputValue() const
    {
        return m_backValue;
    }
    void FirstPersonControllerComponent::SetBackInputValue(const float backValue)
    {
        m_backValue = backValue;
    }
    AZStd::string FirstPersonControllerComponent::GetLeftEventName() const
    {
        return m_strLeft;
    }
    void FirstPersonControllerComponent::SetLeftEventName(const AZStd::string& strLeft)
    {
        m_strLeft = strLeft;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetLeftScale() const
    {
        return m_leftScale;
    }
    void FirstPersonControllerComponent::SetLeftScale(const float leftScale)
    {
        m_leftScale = leftScale;
    }
    float FirstPersonControllerComponent::GetLeftInputValue() const
    {
        return m_leftValue;
    }
    void FirstPersonControllerComponent::SetLeftInputValue(const float leftValue)
    {
        m_leftValue = leftValue;
    }
    AZStd::string FirstPersonControllerComponent::GetRightEventName() const
    {
        return m_strRight;
    }
    void FirstPersonControllerComponent::SetRightEventName(const AZStd::string& strRight)
    {
        m_strRight = strRight;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetRightScale() const
    {
        return m_rightScale;
    }
    void FirstPersonControllerComponent::SetRightScale(const float rightScale)
    {
        m_rightScale = rightScale;
    }
    float FirstPersonControllerComponent::GetRightInputValue() const
    {
        return m_rightValue;
    }
    void FirstPersonControllerComponent::SetRightInputValue(const float rightValue)
    {
        m_rightValue = rightValue;
    }
    AZStd::string FirstPersonControllerComponent::GetYawEventName() const
    {
        return m_strYaw;
    }
    void FirstPersonControllerComponent::SetYawEventName(const AZStd::string& strYaw)
    {
        m_strYaw = strYaw;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetYawInputValue() const
    {
        return m_yawValue;
    }
    void FirstPersonControllerComponent::SetYawInputValue(const float yawValue)
    {
        m_yawValue = yawValue;
    }
    AZStd::string FirstPersonControllerComponent::GetPitchEventName() const
    {
        return m_strPitch;
    }
    void FirstPersonControllerComponent::SetPitchEventName(const AZStd::string& strPitch)
    {
        m_strPitch = strPitch;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetPitchInputValue() const
    {
        return m_pitchValue;
    }
    void FirstPersonControllerComponent::SetPitchInputValue(const float pitchValue)
    {
        m_pitchValue = pitchValue;
    }
    AZStd::string FirstPersonControllerComponent::GetSprintEventName() const
    {
        return m_strSprint;
    }
    void FirstPersonControllerComponent::SetSprintEventName(const AZStd::string& strSprint)
    {
        m_strSprint = strSprint;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetSprintInputValue() const
    {
        return m_sprintValue;
    }
    void FirstPersonControllerComponent::SetSprintInputValue(const float sprintValue)
    {
        m_sprintValue = sprintValue;
    }
    float FirstPersonControllerComponent::GetSprintEffectiveValue() const
    {
        return m_sprintEffectiveValue;
    }
    void FirstPersonControllerComponent::SetSprintEffectiveValue(const float sprintEffectiveValue)
    {
        m_sprintEffectiveValue = sprintEffectiveValue;
    }
    bool FirstPersonControllerComponent::GetSprintInputEngaged() const
    {
        return m_sprintInputEngaged;
    }
    void FirstPersonControllerComponent::SetSprintInputEngaged(const bool sprintInputEngaged)
    {
        m_sprintInputEngaged = sprintInputEngaged;
    }
    AZStd::string FirstPersonControllerComponent::GetCrouchEventName() const
    {
        return m_strCrouch;
    }
    void FirstPersonControllerComponent::SetCrouchEventName(const AZStd::string& strCrouch)
    {
        m_strCrouch = strCrouch;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetCrouchInputValue() const
    {
        return m_crouchValue;
    }
    void FirstPersonControllerComponent::SetCrouchInputValue(const float crouchValue)
    {
        m_crouchValue = crouchValue;
    }
    AZStd::string FirstPersonControllerComponent::GetJumpEventName() const
    {
        return m_strJump;
    }
    void FirstPersonControllerComponent::SetJumpEventName(const AZStd::string& strJump)
    {
        m_strJump = strJump;
        AssignConnectInputEvents();
#ifdef NETWORKFPC
        if (m_networkFPCEnabled && m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->AssignConnectInputEvents();
#endif
    }
    float FirstPersonControllerComponent::GetJumpInputValue() const
    {
        return m_jumpValue;
    }
    void FirstPersonControllerComponent::SetJumpInputValue(const float jumpValue)
    {
        m_jumpValue = jumpValue;
    }
    bool FirstPersonControllerComponent::GetForwardBackCancelOut() const
    {
        return m_forwardBackCancelOut;
    }
    void FirstPersonControllerComponent::SetForwardBackCancelOut(const bool forwardBackCancelOut)
    {
        m_forwardBackCancelOut = forwardBackCancelOut;
    }
    bool FirstPersonControllerComponent::GetGrounded() const
    {
        return m_grounded;
    }
    float FirstPersonControllerComponent::GetFellDistance() const
    {
        return m_fellDistance;
    }
    float FirstPersonControllerComponent::GetSoonFellDistance() const
    {
        return m_soonFellDistance;
    }
    void FirstPersonControllerComponent::SetGroundedForTick(const bool grounded)
    {
        m_scriptGrounded = grounded;
        m_scriptSetGroundTick = true;
    }
    AZ::u16 FirstPersonControllerComponent::GetNumTicksRecentGrounded() const
    {
        return m_numTicksRecentGrounded;
    }
    void FirstPersonControllerComponent::SetNumTicksRecentGrounded(const AZ::u16 numTicksRecentGrounded)
    {
        if (numTicksRecentGrounded >= 1)
            m_numTicksRecentGrounded = numTicksRecentGrounded;
        else
        {
            AZ_Warning("First Person Controller Component", false, "Number of recently ticks recently grounded must be at least 1.");
            m_numTicksRecentGrounded = 1;
        }
        m_prevNTicksGrounded.resize(m_numTicksRecentGrounded);
    }
    bool FirstPersonControllerComponent::GetScriptJump() const
    {
        return m_scriptJump;
    }
    void FirstPersonControllerComponent::SetScriptJump(const bool scriptJump)
    {
        m_scriptJump = scriptJump;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetGroundHitEntityIds() const
    {
        return m_groundHitEntityIds;
    }
    AZStd::vector<AzPhysics::SceneQueryHit> FirstPersonControllerComponent::GetGroundSceneQueryHits() const
    {
        return m_groundHits;
    }
    AZStd::vector<AzPhysics::SceneQueryHit> FirstPersonControllerComponent::GetGroundCloseSceneQueryHits() const
    {
        return m_groundCloseHits;
    }
    AZStd::vector<AzPhysics::SceneQueryHit> FirstPersonControllerComponent::GetGroundCloseCoyoteTimeSceneQueryHits() const
    {
        return m_groundCloseCoyoteTimeHits;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetGroundSumNormalsDirection() const
    {
        if (m_groundHits.empty())
            return AZ::Vector3::CreateAxisZ();
        AZ::Vector3 sumNormals = AZ::Vector3::CreateZero();
        for (AzPhysics::SceneQueryHit hit : m_groundHits)
            sumNormals += hit.m_normal;
        return sumNormals.GetNormalized();
    }
    AZ::Vector3 FirstPersonControllerComponent::GetGroundCloseSumNormalsDirection() const
    {
        if (m_groundCloseHits.empty())
            return AZ::Vector3::CreateZero();
        AZ::Vector3 sumNormals = AZ::Vector3::CreateZero();
        for (AzPhysics::SceneQueryHit hit : m_groundCloseHits)
            sumNormals += hit.m_normal;
        return sumNormals.GetNormalized();
    }
    AzPhysics::SceneQuery::ResultFlags FirstPersonControllerComponent::GetSceneQueryHitResultFlags(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_resultFlags;
    }
    AZ::EntityId FirstPersonControllerComponent::GetSceneQueryHitEntityId(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_entityId;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetSceneQueryHitNormal(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_normal;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetSceneQueryHitPosition(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_position;
    }
    float FirstPersonControllerComponent::GetSceneQueryHitDistance(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_distance;
    }
    Physics::MaterialId FirstPersonControllerComponent::GetSceneQueryHitMaterialId(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_physicsMaterialId;
    }
    AZStd::shared_ptr<Physics::Material> FirstPersonControllerComponent::GetSceneQueryHitMaterialPtr(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_shape->GetMaterial();
    }
    AZ::Data::Asset<Physics::MaterialAsset> FirstPersonControllerComponent::GetSceneQueryHitMaterialAsset(
        const AzPhysics::SceneQueryHit& hit)
    {
        AZStd::shared_ptr<Physics::Material> material = AZStd::rtti_pointer_cast<Physics::Material>(
            AZ::Interface<Physics::MaterialManager>::Get()->GetMaterial(hit.m_physicsMaterialId));

        return material->GetMaterialAsset();
    }
    AZ::Data::AssetId FirstPersonControllerComponent::GetSceneQueryHitMaterialAssetId(const AzPhysics::SceneQueryHit& hit)
    {
        AZStd::shared_ptr<Physics::Material> material = AZStd::rtti_pointer_cast<Physics::Material>(
            AZ::Interface<Physics::MaterialManager>::Get()->GetMaterial(hit.m_physicsMaterialId));

        return material->GetMaterialAsset().GetId();
    }
    float FirstPersonControllerComponent::GetSceneQueryHitDynamicFriction(const AzPhysics::SceneQueryHit& hit)
    {
        AZ::Data::Asset<Physics::MaterialAsset> physicsMaterialAsset =
            AZStd::rtti_pointer_cast<Physics::Material>(
                AZ::Interface<Physics::MaterialManager>::Get()->GetMaterial(hit.m_physicsMaterialId))
                ->GetMaterialAsset();

        AZStd::shared_ptr<PhysX::Material> physxMaterial = AZStd::rtti_pointer_cast<PhysX::Material>(
            AZ::Interface<Physics::MaterialManager>::Get()->FindOrCreateMaterial(hit.m_physicsMaterialId, physicsMaterialAsset));

        return physxMaterial->GetProperty("DynamicFriction").GetValue<float>();
    }
    float FirstPersonControllerComponent::GetSceneQueryHitStaticFriction(const AzPhysics::SceneQueryHit& hit)
    {
        AZ::Data::Asset<Physics::MaterialAsset> physicsMaterialAsset =
            AZStd::rtti_pointer_cast<Physics::Material>(
                AZ::Interface<Physics::MaterialManager>::Get()->GetMaterial(hit.m_physicsMaterialId))
                ->GetMaterialAsset();

        AZStd::shared_ptr<PhysX::Material> physxMaterial = AZStd::rtti_pointer_cast<PhysX::Material>(
            AZ::Interface<Physics::MaterialManager>::Get()->FindOrCreateMaterial(hit.m_physicsMaterialId, physicsMaterialAsset));

        return physxMaterial->GetProperty("StaticFriction").GetValue<float>();
    }
    float FirstPersonControllerComponent::GetSceneQueryHitRestitution(const AzPhysics::SceneQueryHit& hit)
    {
        AZ::Data::Asset<Physics::MaterialAsset> physicsMaterialAsset =
            AZStd::rtti_pointer_cast<Physics::Material>(
                AZ::Interface<Physics::MaterialManager>::Get()->GetMaterial(hit.m_physicsMaterialId))
                ->GetMaterialAsset();

        AZStd::shared_ptr<PhysX::Material> physxMaterial = AZStd::rtti_pointer_cast<PhysX::Material>(
            AZ::Interface<Physics::MaterialManager>::Get()->FindOrCreateMaterial(hit.m_physicsMaterialId, physicsMaterialAsset));

        return physxMaterial->GetProperty("Restitution").GetValue<float>();
    }
    Physics::Shape* FirstPersonControllerComponent::GetSceneQueryHitShapePtr(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_shape;
    }
    bool FirstPersonControllerComponent::GetSceneQueryHitIsInGroupName(const AzPhysics::SceneQueryHit& hit, const AZStd::string& groupName)
    {
        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, groupName, collisionGroup);
        if (success)
            return collisionGroup.IsSet(hit.m_shape->GetCollisionLayer());
        else
            return false;
    }
    AZStd::vector<AzPhysics::SceneQueryHit> FirstPersonControllerComponent::GetCharacterHitsInGroupName(
        const AZStd::string& groupName) const
    {
        AZStd::vector<AzPhysics::SceneQueryHit> characterHitsInGroupName;

        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, groupName, collisionGroup);

        if (success)
            for (auto hit : m_characterHits)
                if (hit.IsValid() && collisionGroup.IsSet(hit.m_shape->GetCollisionLayer()))
                    characterHitsInGroupName.push_back(hit);

        return characterHitsInGroupName;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetEntityIdsCharacterHitInGroupName(const AZStd::string& groupName) const
    {
        AZStd::vector<AZ::EntityId> entityIdsHitByCharacterInGroupName;

        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, groupName, collisionGroup);

        if (success)
            for (auto hit : m_characterHits)
                if (hit.IsValid() && collisionGroup.IsSet(hit.m_shape->GetCollisionLayer()))
                    entityIdsHitByCharacterInGroupName.push_back(hit.m_entityId);

        return entityIdsHitByCharacterInGroupName;
    }
    AzPhysics::SimulatedBodyHandle FirstPersonControllerComponent::GetSceneQueryHitSimulatedBodyHandle(const AzPhysics::SceneQueryHit& hit)
    {
        return hit.m_bodyHandle;
    }
    bool FirstPersonControllerComponent::GetLayerNameIsInGroupName(const AZStd::string& layerName, const AZStd::string& groupName)
    {
        bool groupSuccess = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            groupSuccess, &Physics::CollisionRequests::TryGetCollisionGroupByName, groupName, collisionGroup);
        if (groupSuccess)
        {
            bool layerSuccess = false;
            AzPhysics::CollisionLayer collisionLayer;
            Physics::CollisionRequestBus::BroadcastResult(
                layerSuccess, &Physics::CollisionRequests::TryGetCollisionLayerByName, layerName, collisionLayer);
            if (layerSuccess)
                return collisionGroup.IsSet(collisionLayer);
            else
                return false;
        }
        else
            return false;
    }
    AZStd::string FirstPersonControllerComponent::GetSceneQueryHitLayerName(const AzPhysics::SceneQueryHit& hit)
    {
        AZStd::string layerName;
        Physics::CollisionRequestBus::BroadcastResult(
            layerName, &Physics::CollisionRequests::GetCollisionLayerName, hit.m_shape->GetCollisionLayer());
        return layerName;
    }
    bool FirstPersonControllerComponent::GetGroundClose() const
    {
        return m_groundClose;
    }
    void FirstPersonControllerComponent::SetGroundCloseForTick(const bool groundClose)
    {
        m_scriptGroundClose = groundClose;
        m_scriptSetGroundCloseTick = true;
    }
    AZStd::string FirstPersonControllerComponent::GetGroundedCollisionGroupName() const
    {
        AZStd::string groupName;
        Physics::CollisionRequestBus::BroadcastResult(
            groupName, &Physics::CollisionRequests::GetCollisionGroupName, m_groundedCollisionGroup);
        return groupName;
    }
    void FirstPersonControllerComponent::SetGroundedCollisionGroup(const AZStd::string& groundedCollisionGroupName)
    {
        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, groundedCollisionGroupName, collisionGroup);
        if (success)
        {
            m_groundedCollisionGroup = collisionGroup;
            const AzPhysics::CollisionConfiguration& configuration =
                AZ::Interface<AzPhysics::SystemInterface>::Get()->GetConfiguration()->m_collisionConfig;
            m_groundedCollisionGroupId = configuration.m_collisionGroups.FindGroupIdByName(groundedCollisionGroupName);
        }
    }
    float FirstPersonControllerComponent::GetAirTime() const
    {
        return m_airTime;
    }
    float FirstPersonControllerComponent::GetGravity() const
    {
        return m_gravity;
    }
    void FirstPersonControllerComponent::SetGravity(const float gravity)
    {
        m_gravity = gravity;
        UpdateJumpMaxHoldTime();
    }
    AZ::Vector3 FirstPersonControllerComponent::GetTargetVelocityWorld() const
    {
        return m_targetVelocity;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetTargetVelocityHeading() const
    {
        return AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(m_targetVelocity);
    }
    AZ::Vector3 FirstPersonControllerComponent::GetNextLikelyTranslation() const
    {
        const float deltaTime = m_physicsTimestepScaleFactor *
            (m_networkFPCEnabled ? m_prevNetworkFPCDeltaTime : (m_addVelocityForTimestepVsTick ? m_prevTimestep : m_frameTime));
        return GetEntity()->GetTransform()->GetWorldTM().GetTranslation() + m_targetVelocity * deltaTime;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetNextNextLikelyTranslation() const
    {
        const float deltaTime = m_physicsTimestepScaleFactor *
            (m_networkFPCEnabled ? m_prevNetworkFPCDeltaTime : (m_addVelocityForTimestepVsTick ? m_prevTimestep : m_frameTime));
        return GetNextLikelyTranslation() + m_nextLikelyTargetVelocity * deltaTime;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetNextLikelyTargetVelocityWorld() const
    {
        return m_nextLikelyTargetVelocity;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetNextLikelyTargetVelocityHeading() const
    {
        return AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(m_nextLikelyTargetVelocity);
    }
    float FirstPersonControllerComponent::GetVelocityCloseTolerance() const
    {
        return m_velocityCloseTolerance;
    }
    void FirstPersonControllerComponent::SetVelocityCloseTolerance(const float velocityCloseTolerance)
    {
        m_velocityCloseTolerance = velocityCloseTolerance;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetVelocityXCrossYDirection() const
    {
        return m_velocityXCrossYDirection;
    }
    void FirstPersonControllerComponent::SetVelocityXCrossYDirection(const AZ::Vector3& velocityXCrossYDirection)
    {
        m_velocityXCrossYDirection = velocityXCrossYDirection.GetNormalized();
        if (m_velocityXCrossYDirection.IsZero())
            m_velocityXCrossYDirection = AZ::Vector3::CreateAxisZ();
    }
    AZ::Vector3 FirstPersonControllerComponent::GetVelocityZPosDirection() const
    {
        return m_velocityZPosDirection;
    }
    void FirstPersonControllerComponent::SetVelocityZPosDirection(const AZ::Vector3& velocityZPosDirection)
    {
        m_velocityZPosDirection = velocityZPosDirection.GetNormalized();
        if (m_velocityZPosDirection.IsZero())
            m_velocityZPosDirection = AZ::Vector3::CreateAxisZ();
    }
    AZ::Vector3 FirstPersonControllerComponent::GetSphereCastsAxisDirectionPose() const
    {
        return m_sphereCastsAxisDirectionPose;
    }
    void FirstPersonControllerComponent::SetSphereCastsAxisDirectionPose(const AZ::Vector3& sphereCastsAxisDirectionPose)
    {
        m_sphereCastsAxisDirectionPose = sphereCastsAxisDirectionPose;
        if (m_sphereCastsAxisDirectionPose.IsZero())
            m_sphereCastsAxisDirectionPose = AZ::Vector3::CreateAxisZ();

        // Set the character up direction using the new spherecast direction
        Physics::CharacterRequestBus::Event(
            GetEntityId(), &Physics::CharacterRequestBus::Events::SetUpDirection, m_sphereCastsAxisDirectionPose);
    }
    bool FirstPersonControllerComponent::GetVelocityXCrossYTracksNormal() const
    {
        return m_velocityXCrossYTracksNormal;
    }
    void FirstPersonControllerComponent::SetVelocityXCrossYTracksNormal(const bool velocityXCrossYTracksNormal)
    {
        m_velocityXCrossYTracksNormal = velocityXCrossYTracksNormal;
    }
    bool FirstPersonControllerComponent::GetSpeedReducedWhenMovingUpInclines() const
    {
        return m_movingUpInclineSlowed;
    }
    void FirstPersonControllerComponent::SetSpeedReducedWhenMovingUpInclines(const bool movingUpInclineSlowed)
    {
        m_movingUpInclineSlowed = movingUpInclineSlowed;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetVectorAnglesBetweenVectorsRadians(const AZ::Vector3& v1, const AZ::Vector3& v2)
    {
        if (v1 == v2)
            return AZ::Vector3::CreateZero();
        if (v1 == -v2)
            return AZ::Vector3(AZ::Constants::Pi, AZ::Constants::Pi, AZ::Constants::Pi);
        AZ::Vector3 angle = AZ::Vector3::CreateZero();
        if (v1.AngleSafe(v2) <= AZ::Constants::HalfPi)
            angle = AZ::Quaternion::CreateShortestArc(v1, v2).GetEulerRadians();
        else
            angle = AZ::Quaternion::CreateShortestArc(v1, -v2).GetEulerRadians();
        return angle;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetVectorAnglesBetweenVectorsDegrees(const AZ::Vector3& v1, const AZ::Vector3& v2)
    {
        AZ::Vector3 angle = GetVectorAnglesBetweenVectorsRadians(v1, v2);
        angle.SetX(AZ::RadToDeg(angle.GetX()));
        angle.SetY(AZ::RadToDeg(angle.GetY()));
        angle.SetZ(AZ::RadToDeg(angle.GetZ()));
        return angle;
    }
    float FirstPersonControllerComponent::GetJumpHeldGravityFactor() const
    {
        return m_jumpHeldGravityFactor;
    }
    void FirstPersonControllerComponent::SetJumpHeldGravityFactor(const float jumpHeldGravityFactor)
    {
        m_jumpHeldGravityFactor = jumpHeldGravityFactor;
        UpdateJumpMaxHoldTime();
    }
    float FirstPersonControllerComponent::GetJumpFallingGravityFactor() const
    {
        return m_jumpFallingGravityFactor;
    }
    void FirstPersonControllerComponent::SetJumpFallingGravityFactor(const float jumpFallingGravityFactor)
    {
        m_jumpFallingGravityFactor = jumpFallingGravityFactor;
    }
    float FirstPersonControllerComponent::GetJumpAccelFactor() const
    {
        return m_jumpAccelFactor;
    }
    void FirstPersonControllerComponent::SetJumpAccelFactor(const float jumpAccelFactor)
    {
        m_jumpAccelFactor = jumpAccelFactor;
    }
    bool FirstPersonControllerComponent::GetUpdateXYAscending() const
    {
        return m_updateXYAscending;
    }
    void FirstPersonControllerComponent::SetUpdateXYAscending(const bool updateXYAscending)
    {
        m_updateXYAscending = updateXYAscending;
    }
    bool FirstPersonControllerComponent::GetUpdateXYDescending() const
    {
        return m_updateXYDescending;
    }
    void FirstPersonControllerComponent::SetUpdateXYDescending(const bool updateXYDescending)
    {
        m_updateXYDescending = updateXYDescending;
    }
    bool FirstPersonControllerComponent::GetUpdateXYOnlyNearGround() const
    {
        return m_updateXYOnlyNearGround;
    }
    void FirstPersonControllerComponent::SetUpdateXYOnlyNearGround(const bool updateXYOnlyNearGround)
    {
        m_updateXYOnlyNearGround = updateXYOnlyNearGround;
    }
    bool FirstPersonControllerComponent::GetAddVelocityForTimestepVsTick() const
    {
        return m_addVelocityForTimestepVsTick;
    }
    void FirstPersonControllerComponent::SetAddVelocityForTimestepVsTick(const bool addVelocityForTimestepVsTick)
    {
        m_addVelocityForTimestepVsTick = addVelocityForTimestepVsTick;

        if (m_addVelocityForTimestepVsTick && !m_sceneSimulationStartHandler.IsConnected())
        {
            Physics::DefaultWorldBus::BroadcastResult(m_attachedSceneHandle, &Physics::DefaultWorldRequests::GetDefaultSceneHandle);
            if (m_attachedSceneHandle == AzPhysics::InvalidSceneHandle)
            {
                AZ_Error("First Person Controller Component", false, "Failed to retrieve default scene.");
                return;
            }

            m_sceneSimulationStartHandler = AzPhysics::SceneEvents::OnSceneSimulationStartHandler(
                [this]([[maybe_unused]] AzPhysics::SceneHandle sceneHandle, float fixedDeltaTime)
                {
                    OnSceneSimulationStart(fixedDeltaTime);
                },
                aznumeric_cast<int32_t>(AzPhysics::SceneEvents::PhysicsStartFinishSimulationPriority::Physics));

            m_sceneSimulationFinishHandler = AzPhysics::SceneEvents::OnSceneSimulationFinishHandler(
                [this]([[maybe_unused]] AzPhysics::SceneHandle sceneHandle, [[maybe_unused]] float fixedDeltaTime)
                {
                    OnSceneSimulationFinish(fixedDeltaTime);
                },
                aznumeric_cast<int32_t>(AzPhysics::SceneEvents::PhysicsStartFinishSimulationPriority::Physics));

            auto* sceneInterface = AZ::Interface<AzPhysics::SceneInterface>::Get();

            if (sceneInterface != nullptr)
            {
                sceneInterface->RegisterSceneSimulationStartHandler(m_attachedSceneHandle, m_sceneSimulationStartHandler);
                sceneInterface->RegisterSceneSimulationFinishHandler(m_attachedSceneHandle, m_sceneSimulationFinishHandler);
            }
        }
        else if (!m_addVelocityForTimestepVsTick)
        {
            m_attachedSceneHandle = AzPhysics::InvalidSceneHandle;
            m_sceneSimulationStartHandler.Disconnect();
            m_sceneSimulationFinishHandler.Disconnect();
        }
    }
    float FirstPersonControllerComponent::GetPhysicsTimestepScaleFactor() const
    {
        return m_physicsTimestepScaleFactor;
    }
    void FirstPersonControllerComponent::SetPhysicsTimestepScaleFactor(const float physicsTimestepScaleFactor)
    {
        m_physicsTimestepScaleFactor = physicsTimestepScaleFactor;
    }
    bool FirstPersonControllerComponent::GetScriptSetsTargetVelocityXY() const
    {
        return m_scriptSetsTargetVelocityXY;
    }
    void FirstPersonControllerComponent::SetScriptSetsTargetVelocityXY(const bool scriptSetsTargetVelocityXY)
    {
        m_scriptSetsTargetVelocityXY = scriptSetsTargetVelocityXY;
    }
    AZ::Vector2 FirstPersonControllerComponent::GetScriptTargetVelocityXY() const
    {
        return m_scriptTargetVelocityXY;
    }
    void FirstPersonControllerComponent::SetScriptTargetVelocityXY(const AZ::Vector2& scriptTargetVelocityXY)
    {
        m_scriptTargetVelocityXY = scriptTargetVelocityXY;
    }
    AZ::Vector2 FirstPersonControllerComponent::GetScriptTargetVelocityXYWorld() const
    {
        return AZ::Vector2(AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(AZ::Vector3(m_scriptTargetVelocityXY)));
    }
    void FirstPersonControllerComponent::SetScriptTargetVelocityXYWorld(const AZ::Vector2& scriptTargetVelocityXYWorld)
    {
        m_scriptTargetVelocityXY =
            AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(AZ::Vector3(scriptTargetVelocityXYWorld)));
    }
    float FirstPersonControllerComponent::SlerpHeadings(const float a, const float b, const float t)
    {
        const AZ::Vector2 avec = AZ::Vector2::CreateFromAngle(a);
        const AZ::Vector2 bvec = AZ::Vector2::CreateFromAngle(b);
        const AZ::Vector2 slerpedVec = avec.Slerp(bvec, t);
        float slerpedHeading = slerpedVec.AngleSafe(AZ::Vector2::CreateAxisY());
        if (slerpedVec.GetX() < 0.f)
            slerpedHeading *= -1.f;
        return slerpedHeading;
    }
    float FirstPersonControllerComponent::GetScriptTargetVelocityXYEulerAngle() const
    {
        const AZ::Vector2 worldTargetVelocityXY =
            AZ::Vector2(AZ::Quaternion::CreateRotationZ(m_currentHeading).TransformVector(AZ::Vector3(m_scriptTargetVelocityXY)));
        float angle = worldTargetVelocityXY.AngleSafe(AZ::Vector2::CreateAxisY());
        if (worldTargetVelocityXY.GetX() > 0.f)
            angle *= -1.f;
        return angle;
    }
    float FirstPersonControllerComponent::ConvertVectorToHeading(const AZ::Vector3& convertVector)
    {
        // Ignore the Z component
        float angle = AZ::Vector2(convertVector).AngleSafe(AZ::Vector2::CreateAxisY());
        if (convertVector.GetX() > 0.f)
            angle *= -1.f;
        return angle;
    }
    AZ::Vector2 FirstPersonControllerComponent::GetCorrectedVelocityXY() const
    {
        return m_correctedVelocityXY;
    }
    void FirstPersonControllerComponent::SetCorrectedVelocityXY(const AZ::Vector2& correctedVelocityXY)
    {
        m_velocityXYObstructed = true;
        m_correctedVelocityXY = correctedVelocityXY;
    }
    float FirstPersonControllerComponent::GetCorrectedVelocityZ() const
    {
        return m_correctedVelocityZ;
    }
    void FirstPersonControllerComponent::SetCorrectedVelocityZ(const float correctedVelocityZ)
    {
        m_velocityXYObstructed = true;
        m_correctedVelocityZ = correctedVelocityZ;
    }
    AZ::Vector2 FirstPersonControllerComponent::GetApplyVelocityXY() const
    {
        return m_applyVelocityXY;
    }
    void FirstPersonControllerComponent::SetApplyVelocityXY(const AZ::Vector2& applyVelocityXY)
    {
        m_applyVelocityXY = applyVelocityXY;
        if (m_instantVelocityRotation)
            m_prevApplyVelocityXY =
                AZ::Vector2(AZ::Quaternion::CreateRotationZ(-m_currentHeading).TransformVector(AZ::Vector3(m_applyVelocityXY)));
        else
            m_prevApplyVelocityXY = m_applyVelocityXY;
    }
    AZ::Vector2 FirstPersonControllerComponent::GetNextLikelyApplyVelocityXY() const
    {
        return m_nextLikelyApplyVelocityXY;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetAddVelocityWorld() const
    {
        return m_addVelocityWorld;
    }
    void FirstPersonControllerComponent::SetAddVelocityWorld(const AZ::Vector3& addVelocityWorld)
    {
        m_addVelocityWorld = addVelocityWorld;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetAddVelocityHeading() const
    {
        return m_addVelocityHeading;
    }
    void FirstPersonControllerComponent::SetAddVelocityHeading(const AZ::Vector3& addVelocityHeading)
    {
        m_addVelocityHeading = addVelocityHeading;
    }
    float FirstPersonControllerComponent::GetApplyVelocityZ() const
    {
        return m_applyVelocityZ;
    }
    void FirstPersonControllerComponent::SetApplyVelocityZ(const float applyVelocityZ)
    {
        SetGroundedForTick(false);
        m_applyVelocityZ = applyVelocityZ;
    }
    float FirstPersonControllerComponent::GetNextLikelyApplyVelocityZ() const
    {
        return m_nextLikelyApplyVelocityZ;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetLinearImpulse() const
    {
        return m_linearImpulse;
    }
    void FirstPersonControllerComponent::SetLinearImpulse(const AZ::Vector3& linearImpulse)
    {
        m_linearImpulse = linearImpulse;
    }
    void FirstPersonControllerComponent::ApplyLinearImpulse(const AZ::Vector3& addLinearImpulse)
    {
        m_linearImpulse += addLinearImpulse;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetInitVelocityFromImpulse() const
    {
        return m_initVelocityFromImpulse;
    }
    void FirstPersonControllerComponent::SetInitVelocityFromImpulse(const AZ::Vector3& initVelocityFromImpulse)
    {
        m_initVelocityFromImpulse = initVelocityFromImpulse;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetVelocityFromImpulse() const
    {
        return m_velocityFromImpulse;
    }
    void FirstPersonControllerComponent::SetVelocityFromImpulse(const AZ::Vector3& velocityFromImpulse)
    {
        m_velocityFromImpulse = velocityFromImpulse;
    }
    bool FirstPersonControllerComponent::GetEnableImpulses() const
    {
        return m_enableImpulses;
    }
    void FirstPersonControllerComponent::SetEnableImpulses(const bool enableImpulses)
    {
        m_enableImpulses = enableImpulses;
        if (!m_enableImpulses)
            m_linearImpulse = AZ::Vector3::CreateZero();
    }
    // GetEnableImpulsesAndNotDecelUsesFriction() is not exposed to the request bus, it's used for the visibility attribute in the editor
    bool FirstPersonControllerComponent::GetEnableImpulsesAndNotDecelUsesFriction() const
    {
        return GetEnableImpulses() && !m_impulseDecelUsesFriction;
    }
    bool FirstPersonControllerComponent::GetImpulseDecelUsesFriction() const
    {
        return m_impulseDecelUsesFriction;
    }
    void FirstPersonControllerComponent::SetImpulseDecelUsesFriction(const bool impulseDecelUsesFriction)
    {
        m_impulseDecelUsesFriction = impulseDecelUsesFriction;
    }
    float FirstPersonControllerComponent::GetImpulseLinearDamp() const
    {
        return m_impulseLinearDamp;
    }
    void FirstPersonControllerComponent::SetImpulseLinearDamp(const float impulseLinearDamp)
    {
        m_impulseLinearDamp = AZ::GetMax(impulseLinearDamp, 0.f);
    }
    float FirstPersonControllerComponent::GetImpulseConstantDecel() const
    {
        return m_impulseConstantDecel;
    }
    void FirstPersonControllerComponent::SetImpulseConstantDecel(const float impulseConstantDecel)
    {
        m_impulseConstantDecel = AZ::GetMax(impulseConstantDecel, 0.f);
    }
    float FirstPersonControllerComponent::GetImpulseTotalLerpTime() const
    {
        return m_impulseTotalLerpTime;
    }
    void FirstPersonControllerComponent::SetImpulseTotalLerpTime(const float impulseTotalLerpTime)
    {
        m_impulseTotalLerpTime = AZ::GetMax(impulseTotalLerpTime, 0.f);
    }
    float FirstPersonControllerComponent::GetImpulseLerpTime() const
    {
        return m_impulseLerpTime;
    }
    void FirstPersonControllerComponent::SetImpulseLerpTime(const float impulseLerpTime)
    {
        m_impulseLerpTime = AZ::GetMax(impulseLerpTime, 0.f);
    }
    float FirstPersonControllerComponent::GetCharacterMass() const
    {
        return m_characterMass;
    }
    void FirstPersonControllerComponent::SetCharacterMass(const float characterMass)
    {
        m_characterMass = AZ::GetMax(characterMass, 0.f);
    }
    bool FirstPersonControllerComponent::GetEnableCharacterHits() const
    {
        return m_enableCharacterHits;
    }
    void FirstPersonControllerComponent::SetEnableCharacterHits(const bool enableCharacterHits)
    {
        m_enableCharacterHits = enableCharacterHits;
        if (!m_enableCharacterHits)
            m_characterHits.clear();
    }
    float FirstPersonControllerComponent::GetHitRadiusPercentageIncrease() const
    {
        return m_hitRadiusPercentageIncrease;
    }
    void FirstPersonControllerComponent::SetHitRadiusPercentageIncrease(const float hitRadiusPercentageIncrease)
    {
        m_hitRadiusPercentageIncrease = hitRadiusPercentageIncrease;
    }
    float FirstPersonControllerComponent::GetHitRadiusPercentageIncreaseWhileIdle() const
    {
        return m_hitRadiusPercentageIncreaseWhileIdle;
    }
    void FirstPersonControllerComponent::SetHitRadiusPercentageIncreaseWhileIdle(const float hitRadiusPercentageIncreaseWhileIdle)
    {
        m_hitRadiusPercentageIncreaseWhileIdle = hitRadiusPercentageIncreaseWhileIdle;
    }
    float FirstPersonControllerComponent::GetHitHeightPercentageIncrease() const
    {
        return m_hitHeightPercentageIncrease;
    }
    void FirstPersonControllerComponent::SetHitHeightPercentageIncrease(const float hitHeightPercentageIncrease)
    {
        m_hitHeightPercentageIncrease = hitHeightPercentageIncrease;
    }
    float FirstPersonControllerComponent::GetHitExtraProjectionPercentage() const
    {
        return m_hitExtraProjectionPercentage;
    }
    void FirstPersonControllerComponent::SetHitExtraProjectionPercentage(const float hitExtraProjectionPercentage)
    {
        m_hitExtraProjectionPercentage = hitExtraProjectionPercentage;
    }
    AZStd::string FirstPersonControllerComponent::GetCharacterHitCollisionGroupName() const
    {
        AZStd::string groupName;
        Physics::CollisionRequestBus::BroadcastResult(
            groupName, &Physics::CollisionRequests::GetCollisionGroupName, m_characterHitCollisionGroup);
        return groupName;
    }
    void FirstPersonControllerComponent::SetCharacterHitCollisionGroupByName(const AZStd::string& characterHitCollisionGroupName)
    {
        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, characterHitCollisionGroupName, collisionGroup);
        if (success)
        {
            m_characterHitCollisionGroup = collisionGroup;
            const AzPhysics::CollisionConfiguration& configuration =
                AZ::Interface<AzPhysics::SystemInterface>::Get()->GetConfiguration()->m_collisionConfig;
            m_characterHitCollisionGroupId = configuration.m_collisionGroups.FindGroupIdByName(characterHitCollisionGroupName);
        }
    }
    AzPhysics::SceneQuery::QueryType FirstPersonControllerComponent::GetCharacterHitBy() const
    {
        // 0 = Static
        // 1 = Dynamic
        // 2 = StaticAndDynamic
        return m_characterHitBy;
    }
    void FirstPersonControllerComponent::SetCharacterHitBy(const AzPhysics::SceneQuery::QueryType& characterHitBy)
    {
        // 0 = Static
        // 1 = Dynamic
        // 2 = StaticAndDynamic
        m_characterHitBy = characterHitBy;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetCharacterHitEntityIds() const
    {
        return m_characterHitEntityIds;
    }
    AZStd::vector<AzPhysics::SceneQueryHit> FirstPersonControllerComponent::GetCharacterSceneQueryHits() const
    {
        return m_characterHits;
    }
    float FirstPersonControllerComponent::GetJumpInitialVelocity() const
    {
        return m_jumpInitialVelocity;
    }
    void FirstPersonControllerComponent::SetJumpInitialVelocity(const float jumpInitialVelocity)
    {
        m_jumpInitialVelocity = jumpInitialVelocity;
        UpdateJumpMaxHoldTime();
    }
    float FirstPersonControllerComponent::GetJumpSecondInitialVelocity() const
    {
        return m_jumpSecondInitialVelocity;
    }
    void FirstPersonControllerComponent::SetJumpSecondInitialVelocity(const float jumpSecondInitialVelocity)
    {
        m_jumpSecondInitialVelocity = jumpSecondInitialVelocity;
    }
    bool FirstPersonControllerComponent::GetJumpReqRepress() const
    {
        return m_jumpReqRepress;
    }
    void FirstPersonControllerComponent::SetJumpReqRepress(const bool jumpReqRepress)
    {
        m_jumpReqRepress = jumpReqRepress;
    }
    bool FirstPersonControllerComponent::GetJumpRepressHoldCausesJump() const
    {
        return m_jumpRepressHoldCausesJump;
    }
    void FirstPersonControllerComponent::SetJumpRepressHoldCausesJump(const bool jumpRepressHoldCausesJump)
    {
        m_jumpRepressHoldCausesJump = jumpRepressHoldCausesJump;
    }
    bool FirstPersonControllerComponent::GetJumpHeldKeepsJumping() const
    {
        return m_jumpHeldKeepsJumping;
    }
    void FirstPersonControllerComponent::SetJumpHeldKeepsJumping(const bool jumpHeldKeepsJumping)
    {
        m_jumpHeldKeepsJumping = jumpHeldKeepsJumping;
    }
    bool FirstPersonControllerComponent::GetJumpHeld() const
    {
        return m_jumpHeld;
    }
    void FirstPersonControllerComponent::SetJumpHeld(const bool jumpHeld)
    {
        m_jumpHeld = jumpHeld;
    }
    bool FirstPersonControllerComponent::GetDoubleJump() const
    {
        return m_doubleJumpEnabled;
    }
    void FirstPersonControllerComponent::SetDoubleJump(const bool doubleJumpEnabled)
    {
        m_doubleJumpEnabled = doubleJumpEnabled;
    }
    bool FirstPersonControllerComponent::GetFinalJumpPerformed() const
    {
        return m_onFinalJump;
    }
    void FirstPersonControllerComponent::SetFinalJumpPerformed(const bool onFinalJump)
    {
        m_onFinalJump = onFinalJump;
    }
    float FirstPersonControllerComponent::GetGroundedOffset() const
    {
        return m_groundedSphereCastOffset;
    }
    void FirstPersonControllerComponent::SetGroundedOffset(const float groundedSphereCastOffset)
    {
        m_groundedSphereCastOffset = groundedSphereCastOffset;
    }
    float FirstPersonControllerComponent::GetGroundedExtraOffsetMultiplayerDynamic() const
    {
        return m_groundedExtraOffsetMultiplayerDynamic;
    }
    void FirstPersonControllerComponent::SetGroundedExtraOffsetMultiplayerDynamic(const float groundedExtraOffsetMultiplayerDynamic)
    {
        m_groundedExtraOffsetMultiplayerDynamic = groundedExtraOffsetMultiplayerDynamic;
    }
    float FirstPersonControllerComponent::GetGroundCloseOffset() const
    {
        return m_groundCloseSphereCastOffset;
    }
    void FirstPersonControllerComponent::SetGroundCloseOffset(const float groundCloseSphereCastOffset)
    {
        m_groundCloseSphereCastOffset = groundCloseSphereCastOffset;
    }
    float FirstPersonControllerComponent::GetGroundCloseCoyoteTimeOffset() const
    {
        return m_groundCloseCoyoteTimeOffset;
    }
    void FirstPersonControllerComponent::SetGroundCloseCoyoteTimeOffset(const float groundCloseCoyoteTimeOffset)
    {
        m_groundCloseCoyoteTimeOffset = groundCloseCoyoteTimeOffset;
    }
    float FirstPersonControllerComponent::GetJumpHoldDistance() const
    {
        return m_jumpHoldDistance;
    }
    void FirstPersonControllerComponent::SetJumpHoldDistance(const float jumpHoldDistance)
    {
        m_jumpHoldDistance = jumpHoldDistance;
        UpdateJumpMaxHoldTime();
    }
    float FirstPersonControllerComponent::GetJumpHeadSphereCastOffset() const
    {
        return m_jumpHeadSphereCastOffset;
    }
    void FirstPersonControllerComponent::SetJumpHeadSphereCastOffset(const float jumpHeadSphereCastOffset)
    {
        m_jumpHeadSphereCastOffset = jumpHeadSphereCastOffset;
    }
    bool FirstPersonControllerComponent::GetHeadHitSetsApogee() const
    {
        return m_headHitSetsApogee;
    }
    void FirstPersonControllerComponent::SetHeadHitSetsApogee(const bool headHitSetsApogee)
    {
        m_headHitSetsApogee = headHitSetsApogee;
    }
    float FirstPersonControllerComponent::GetFellFromHeight() const
    {
        return m_fellFromHeight;
    }
    void FirstPersonControllerComponent::SetFellFromHeight(const float fellFromHeight)
    {
        m_fellFromHeight = fellFromHeight;
    }
    bool FirstPersonControllerComponent::GetHeadHit() const
    {
        return m_headHit;
    }
    void FirstPersonControllerComponent::SetHeadHit(const bool headHit)
    {
        m_headHit = headHit;
    }
    bool FirstPersonControllerComponent::GetJumpHeadIgnoreDynamicRigidBodies() const
    {
        return m_jumpHeadIgnoreDynamicRigidBodies;
    }
    void FirstPersonControllerComponent::SetJumpHeadIgnoreDynamicRigidBodies(const bool jumpHeadIgnoreDynamicRigidBodies)
    {
        m_jumpHeadIgnoreDynamicRigidBodies = jumpHeadIgnoreDynamicRigidBodies;
    }
    AZStd::string FirstPersonControllerComponent::GetHeadCollisionGroupName() const
    {
        AZStd::string groupName;
        Physics::CollisionRequestBus::BroadcastResult(groupName, &Physics::CollisionRequests::GetCollisionGroupName, m_headCollisionGroup);
        return groupName;
    }
    void FirstPersonControllerComponent::SetHeadCollisionGroupByName(const AZStd::string& headCollisionGroupName)
    {
        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, headCollisionGroupName, collisionGroup);
        if (success)
        {
            m_headCollisionGroup = collisionGroup;
            const AzPhysics::CollisionConfiguration& configuration =
                AZ::Interface<AzPhysics::SystemInterface>::Get()->GetConfiguration()->m_collisionConfig;
            m_headCollisionGroupId = configuration.m_collisionGroups.FindGroupIdByName(headCollisionGroupName);
        }
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetHeadHitEntityIds() const
    {
        return m_headHitEntityIds;
    }
    bool FirstPersonControllerComponent::GetJumpWhileCrouched() const
    {
        return m_jumpWhileCrouched;
    }
    void FirstPersonControllerComponent::SetJumpWhileCrouched(const bool jumpWhileCrouched)
    {
        m_jumpWhileCrouched = jumpWhileCrouched;
    }
    float FirstPersonControllerComponent::GetCoyoteTime() const
    {
        return m_coyoteTime;
    }
    void FirstPersonControllerComponent::SetCoyoteTime(const float coyoteTime)
    {
        m_coyoteTime = coyoteTime;
    }
    bool FirstPersonControllerComponent::GetCoyoteTimeNoGravityActive() const
    {
        return m_coyoteTimeNoGravityActive;
    }
    void FirstPersonControllerComponent::SetCoyoteTimeNoGravityActive(const bool coyoteTimeNoGravityActive)
    {
        m_coyoteTimeNoGravityActive = coyoteTimeNoGravityActive;
    }
    // GetCoyoteTimeNotZero() is not exposed to the request bus, it's used for the visibility attribute in the editor
    bool FirstPersonControllerComponent::GetCoyoteTimeGreaterThanZero() const
    {
        return m_coyoteTime > 0.f;
    }
    bool FirstPersonControllerComponent::GetUngroundedDueToJump() const
    {
        return m_ungroundedDueToJump;
    }
    void FirstPersonControllerComponent::SetUngroundedDueToJump(const bool ungroundedDueToJump)
    {
        m_ungroundedDueToJump = ungroundedDueToJump;
    }
    bool FirstPersonControllerComponent::GetApplyGravityDuringCoyoteTime() const
    {
        return m_applyGravityDuringCoyoteTime;
    }
    void FirstPersonControllerComponent::SetApplyGravityDuringCoyoteTime(const bool applyGravityDuringCoyoteTime)
    {
        m_applyGravityDuringCoyoteTime = applyGravityDuringCoyoteTime;
    }
    bool FirstPersonControllerComponent::GetCoyoteTimeTracksLastNormal() const
    {
        return m_coyoteTimeTracksLastNormal;
    }
    // GetCoyoteTimeGreaterThanZeroAndNoGravityDuring() is not exposed to the request bus, it's used for visibility in the editor
    bool FirstPersonControllerComponent::GetCoyoteTimeGreaterThanZeroAndNoGravityDuring() const
    {
        return !m_applyGravityDuringCoyoteTime && GetCoyoteTimeGreaterThanZero();
    }
    void FirstPersonControllerComponent::SetCoyoteTimeTracksLastNormal(const bool coyoteTimeTracksLastNormal)
    {
        m_coyoteTimeTracksLastNormal = coyoteTimeTracksLastNormal;
    }
    bool FirstPersonControllerComponent::GetStandPrevented() const
    {
        return m_standPrevented;
    }
    void FirstPersonControllerComponent::SetStandPrevented(const bool standPrevented)
    {
        m_standPrevented = standPrevented;
        if (m_standPrevented)
            m_standPreventedViaScript = true;
        else
            m_standPreventedViaScript = false;
    }
    bool FirstPersonControllerComponent::GetStandIgnoreDynamicRigidBodies() const
    {
        return m_standIgnoreDynamicRigidBodies;
    }
    void FirstPersonControllerComponent::SetStandIgnoreDynamicRigidBodies(const bool standIgnoreDynamicRigidBodies)
    {
        m_standIgnoreDynamicRigidBodies = standIgnoreDynamicRigidBodies;
    }
    AZStd::string FirstPersonControllerComponent::GetStandCollisionGroupName() const
    {
        AZStd::string groupName;
        Physics::CollisionRequestBus::BroadcastResult(groupName, &Physics::CollisionRequests::GetCollisionGroupName, m_standCollisionGroup);
        return groupName;
    }
    void FirstPersonControllerComponent::SetStandCollisionGroupByName(const AZStd::string& standCollisionGroupName)
    {
        bool success = false;
        AzPhysics::CollisionGroup collisionGroup;
        Physics::CollisionRequestBus::BroadcastResult(
            success, &Physics::CollisionRequests::TryGetCollisionGroupByName, standCollisionGroupName, collisionGroup);
        if (success)
        {
            m_standCollisionGroup = collisionGroup;
            const AzPhysics::CollisionConfiguration& configuration =
                AZ::Interface<AzPhysics::SystemInterface>::Get()->GetConfiguration()->m_collisionConfig;
            m_standCollisionGroupId = configuration.m_collisionGroups.FindGroupIdByName(standCollisionGroupName);
        }
    }
    AZStd::string FirstPersonControllerComponent::GetCollisionGroupName(AzPhysics::CollisionGroup& collisionGroup) const
    {
        AZStd::string groupName;
        Physics::CollisionRequestBus::BroadcastResult(groupName, &Physics::CollisionRequests::GetCollisionGroupName, collisionGroup);
        return groupName;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetStandPreventedEntityIds() const
    {
        return m_standPreventedEntityIds;
    }
    float FirstPersonControllerComponent::GetGroundSphereCastsRadiusPercentageIncrease() const
    {
        return m_groundSphereCastsRadiusPercentageIncrease;
    }
    void FirstPersonControllerComponent::SetGroundSphereCastsRadiusPercentageIncrease(const float groundSphereCastsRadiusPercentageIncrease)
    {
        m_groundSphereCastsRadiusPercentageIncrease = groundSphereCastsRadiusPercentageIncrease;
    }
    float FirstPersonControllerComponent::GetGroundCloseCoyoteTimeRadiusPercentageIncrease() const
    {
        return m_groundCloseCoyoteTimeRadiusPercentageIncrease;
    }
    void FirstPersonControllerComponent::SetGroundCloseCoyoteTimeRadiusPercentageIncrease(
        const float groundCloseCoyoteTimeRadiusPercentageIncrease)
    {
        m_groundCloseCoyoteTimeRadiusPercentageIncrease = groundCloseCoyoteTimeRadiusPercentageIncrease;
    }
    float FirstPersonControllerComponent::GetMaxGroundedAngleDegrees() const
    {
        return m_maxGroundedAngleDegrees;
    }
    void FirstPersonControllerComponent::SetMaxGroundedAngleDegrees(const float maxGroundedAngleDegrees)
    {
        m_maxGroundedAngleDegrees = maxGroundedAngleDegrees;
    }
    float FirstPersonControllerComponent::GetTopWalkSpeed() const
    {
        return m_speed;
    }
    void FirstPersonControllerComponent::SetTopWalkSpeed(const float speed)
    {
        m_speed = speed;
    }
    float FirstPersonControllerComponent::GetWalkAcceleration() const
    {
        return m_accel;
    }
    void FirstPersonControllerComponent::SetWalkAcceleration(const float accel)
    {
        m_accel = accel;
    }
    float FirstPersonControllerComponent::GetTotalLerpTime() const
    {
        return m_totalLerpTime;
    }
    void FirstPersonControllerComponent::SetTotalLerpTime(const float totalLerpTime)
    {
        m_totalLerpTime = totalLerpTime;
    }
    float FirstPersonControllerComponent::GetLerpTime() const
    {
        return m_lerpTime;
    }
    void FirstPersonControllerComponent::SetLerpTime(const float lerpTime)
    {
        m_lerpTime = lerpTime;
    }
    float FirstPersonControllerComponent::GetDecelerationFactor() const
    {
        return m_decel;
    }
    void FirstPersonControllerComponent::SetDecelerationFactor(const float decel)
    {
        m_decel = decel;
    }
    float FirstPersonControllerComponent::GetOpposingDecel() const
    {
        return m_opposingDecel;
    }
    void FirstPersonControllerComponent::SetOpposingDecel(const float opposingDecel)
    {
        m_opposingDecel = opposingDecel;
    }
    bool FirstPersonControllerComponent::GetAccelerating() const
    {
        return m_accelerating;
    }
    bool FirstPersonControllerComponent::GetDecelerationFactorApplied() const
    {
        return m_decelerationFactorApplied;
    }
    bool FirstPersonControllerComponent::GetOpposingDecelFactorApplied() const
    {
        return m_opposingDecelFactorApplied;
    }
    bool FirstPersonControllerComponent::GetInstantVelocityRotation() const
    {
        return m_instantVelocityRotation;
    }
    void FirstPersonControllerComponent::SetInstantVelocityRotation(const bool instantVelocityRotation)
    {
        m_instantVelocityRotation = instantVelocityRotation;
    }
    bool FirstPersonControllerComponent::GetVelocityXYIgnoresObstacles() const
    {
        return m_velocityXYIgnoresObstacles;
    }
    void FirstPersonControllerComponent::SetVelocityXYIgnoresObstacles(const bool velocityXYIgnoresObstacles)
    {
        m_velocityXYIgnoresObstacles = velocityXYIgnoresObstacles;
    }
    bool FirstPersonControllerComponent::GetGravityIgnoresObstacles() const
    {
        return m_gravityIgnoresObstacles;
    }
    void FirstPersonControllerComponent::SetGravityIgnoresObstacles(const bool gravityIgnoresObstacles)
    {
        m_gravityIgnoresObstacles = gravityIgnoresObstacles;
    }
    bool FirstPersonControllerComponent::GetPosZIgnoresObstacles() const
    {
        return m_posZIgnoresObstacles;
    }
    void FirstPersonControllerComponent::SetPosZIgnoresObstacles(const bool posZIgnoresObstacles)
    {
        m_posZIgnoresObstacles = posZIgnoresObstacles;
    }
    bool FirstPersonControllerComponent::GetJumpAllowedWhenGravityPrevented() const
    {
        return m_jumpAllowedWhenGravityPrevented;
    }
    void FirstPersonControllerComponent::SetJumpAllowedWhenGravityPrevented(const bool jumpAllowedWhenGravityPrevented)
    {
        m_jumpAllowedWhenGravityPrevented = jumpAllowedWhenGravityPrevented;
    }
    bool FirstPersonControllerComponent::GetVelocityXYObstructed() const
    {
        return m_velocityXYObstructed;
    }
    void FirstPersonControllerComponent::SetVelocityXYObstructed(const bool velocityXYObstructed)
    {
        m_velocityXYObstructed = velocityXYObstructed;
    }
    bool FirstPersonControllerComponent::GetGravityPrevented() const
    {
        return m_gravityPrevented[1];
    }
    void FirstPersonControllerComponent::SetGravityPrevented(const bool gravityPrevented)
    {
        m_gravityPrevented[0] = m_gravityPrevented[1] = gravityPrevented;
    }
    float FirstPersonControllerComponent::GetSprintScaleForward() const
    {
        return m_sprintScaleForward;
    }
    void FirstPersonControllerComponent::SetSprintScaleForward(const float sprintScaleForward)
    {
        m_sprintScaleForward = sprintScaleForward;
    }
    float FirstPersonControllerComponent::GetSprintScaleBack() const
    {
        return m_sprintScaleBack;
    }
    void FirstPersonControllerComponent::SetSprintScaleBack(const float sprintScaleBack)
    {
        m_sprintScaleBack = sprintScaleBack;
    }
    float FirstPersonControllerComponent::GetSprintScaleLeft() const
    {
        return m_sprintScaleLeft;
    }
    void FirstPersonControllerComponent::SetSprintScaleLeft(const float sprintScaleLeft)
    {
        m_sprintScaleLeft = sprintScaleLeft;
    }
    float FirstPersonControllerComponent::GetSprintScaleRight() const
    {
        return m_sprintScaleRight;
    }
    void FirstPersonControllerComponent::SetSprintScaleRight(const float sprintScaleRight)
    {
        m_sprintScaleRight = sprintScaleRight;
    }
    float FirstPersonControllerComponent::GetSprintAccelScale() const
    {
        return m_sprintAccelScale;
    }
    void FirstPersonControllerComponent::SetSprintAccelScale(const float sprintAccelScale)
    {
        m_sprintAccelScale = sprintAccelScale;
    }
    float FirstPersonControllerComponent::GetSprintAccumulatedAccel() const
    {
        return m_sprintAccumulatedAccel;
    }
    void FirstPersonControllerComponent::SetSprintAccumulatedAccel(const float sprintAccumulatedAccel)
    {
        m_sprintAccumulatedAccel = sprintAccumulatedAccel;
    }
    float FirstPersonControllerComponent::GetSprintMaxTime() const
    {
        return m_sprintMaxTime;
    }
    void FirstPersonControllerComponent::SetSprintMaxTime(const float sprintMaxTime)
    {
        m_sprintMaxTime = sprintMaxTime;
        m_staminaPercentage = (m_sprintCooldownTimer == 0.f) ? 100.f * (m_sprintMaxTime - m_sprintHeldDuration) / m_sprintMaxTime : 0.f;
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->SetSprintMaxTime(m_sprintMaxTime);
#endif
    }
    float FirstPersonControllerComponent::GetSprintHeldTime() const
    {
        return m_sprintHeldDuration;
    }
    void FirstPersonControllerComponent::SetSprintHeldTime(const float sprintHeldDuration)
    {
        const float prevSprintHeldDuration = m_sprintHeldDuration;
        if (sprintHeldDuration <= m_sprintMaxTime)
            m_sprintHeldDuration = sprintHeldDuration;
        else
            m_sprintHeldDuration = m_sprintMaxTime;
        m_staminaPercentage = (m_sprintCooldownTimer == 0.f) ? 100.f * (m_sprintMaxTime - m_sprintHeldDuration) / m_sprintMaxTime : 0.f;
        if (m_staminaPercentage == 0.f)
            FirstPersonControllerComponentNotificationBus::Event(
                GetEntityId(), &FirstPersonControllerComponentNotifications::OnStaminaReachedZero);
        if (m_sprintHeldDuration > prevSprintHeldDuration)
        {
            m_staminaDecreasing = true;
            m_staminaIncreasing = false;
        }
        else if (m_sprintHeldDuration < prevSprintHeldDuration)
        {
            m_staminaDecreasing = false;
            m_staminaIncreasing = true;
        }
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->SetStaminaPercentage(m_staminaPercentage);
#endif
    }
    float FirstPersonControllerComponent::GetSprintRegenRate() const
    {
        return m_sprintRegenRate;
    }
    void FirstPersonControllerComponent::SetSprintRegenRate(const float sprintRegenRate)
    {
        m_sprintRegenRate = sprintRegenRate;
    }
    float FirstPersonControllerComponent::GetStaminaPercentage() const
    {
        return m_staminaPercentage;
    }
    void FirstPersonControllerComponent::SetStaminaPercentage(const float staminaPercentage)
    {
        const float prevStaminaPercentage = m_staminaPercentage;
        if (staminaPercentage >= 0.f && staminaPercentage <= 100.f)
            m_staminaPercentage = staminaPercentage;
        else if (staminaPercentage < 0.f)
            m_staminaPercentage = 0.f;
        else
            m_staminaPercentage = 100.f;
        m_sprintHeldDuration = m_sprintMaxTime - m_sprintMaxTime * m_staminaPercentage / 100.f;
        if (m_staminaPercentage < prevStaminaPercentage)
        {
            m_staminaDecreasing = true;
            m_staminaIncreasing = false;
        }
        else if (m_staminaPercentage > prevStaminaPercentage)
        {
            m_staminaDecreasing = false;
            m_staminaIncreasing = true;
        }
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->SetStaminaPercentage(m_staminaPercentage);
#endif
    }
    bool FirstPersonControllerComponent::GetStaminaIncreasing() const
    {
        return m_staminaIncreasing;
    }
    bool FirstPersonControllerComponent::GetStaminaDecreasing() const
    {
        return m_staminaDecreasing;
    }
    bool FirstPersonControllerComponent::GetSprintUsesStamina() const
    {
        return m_sprintUsesStamina;
    }
    void FirstPersonControllerComponent::SetSprintUsesStamina(const bool sprintUsesStamina)
    {
        m_sprintUsesStamina = sprintUsesStamina;
    }
    bool FirstPersonControllerComponent::GetRegenerateStaminaAutomatically() const
    {
        return m_regenerateStaminaAutomatically;
    }
    void FirstPersonControllerComponent::SetRegenerateStaminaAutomatically(const bool regenerateStaminaAutomatically)
    {
        m_regenerateStaminaAutomatically = regenerateStaminaAutomatically;
    }
    bool FirstPersonControllerComponent::GetSprinting() const
    {
        float currentSpeed = m_correctedVelocityXY.GetLength();

        if (AZ::IsClose(currentSpeed, 0.f))
            return false;

        float topWalkSpeedInDirection = m_speed *
            CreateEllipseScaledVector(m_correctedVelocityXY.GetNormalized(), m_forwardScale, m_backScale, m_leftScale, m_rightScale)
                .GetLength();
        if (m_movingUpInclineSlowed)
        {
            currentSpeed *= m_movingUpInclineFactor;
            topWalkSpeedInDirection *= m_movingUpInclineFactor;
        }

        if (m_sprintVelocityAdjust != 1.f && (m_standing || m_sprintWhileCrouched) && currentSpeed > topWalkSpeedInDirection)
            return true;
        return false;
    }
    float FirstPersonControllerComponent::GetSprintTotalCooldownTime() const
    {
        return m_sprintTotalCooldownTime;
    }
    void FirstPersonControllerComponent::SetSprintTotalCooldownTime(const float sprintTotalCooldownTime)
    {
        m_sprintTotalCooldownTime = sprintTotalCooldownTime;
        m_sprintPauseTime = (m_sprintTotalCooldownTime > m_sprintMaxTime) ? 0.f : 0.1f * m_sprintTotalCooldownTime;
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->SetSprintTotalCooldownTime(m_sprintTotalCooldownTime);
#endif
    }
    float FirstPersonControllerComponent::GetSprintCooldownTimer() const
    {
        return m_sprintCooldownTimer;
    }
    void FirstPersonControllerComponent::SetSprintCooldownTimer(const float sprintCooldownTimer)
    {
        m_sprintCooldownTimer = sprintCooldownTimer;
    }
    float FirstPersonControllerComponent::GetSprintPauseTime() const
    {
        return m_sprintPauseTime;
    }
    void FirstPersonControllerComponent::SetSprintPauseTime(const float sprintPauseTime)
    {
        m_sprintPauseTime = sprintPauseTime;
    }
    float FirstPersonControllerComponent::GetSprintPause() const
    {
        return m_sprintPause;
    }
    void FirstPersonControllerComponent::SetSprintPause(const float sprintPause)
    {
        m_sprintPause = sprintPause;
    }
    bool FirstPersonControllerComponent::GetSprintBackwards() const
    {
        return m_sprintBackwards;
    }
    void FirstPersonControllerComponent::SetSprintBackwards(const bool sprintBackwards)
    {
        m_sprintBackwards = sprintBackwards;
    }
    bool FirstPersonControllerComponent::GetSprintWhileCrouched() const
    {
        return m_sprintWhileCrouched;
    }
    void FirstPersonControllerComponent::SetSprintWhileCrouched(const bool sprintWhileCrouched)
    {
        m_sprintWhileCrouched = sprintWhileCrouched;
    }
    bool FirstPersonControllerComponent::GetSprintInAir() const
    {
        return m_sprintInAir;
    }
    void FirstPersonControllerComponent::SetSprintInAir(const bool sprintInAir)
    {
        m_sprintInAir = sprintInAir;
    }
    bool FirstPersonControllerComponent::GetSprintEnableToggle() const
    {
        return m_sprintEnableToggle;
    }
    void FirstPersonControllerComponent::SetSprintEnableToggle(const bool sprintEnableToggle)
    {
        m_sprintEnableToggle = sprintEnableToggle;
    }
    bool FirstPersonControllerComponent::GetSprintToggleAutomatically() const
    {
        return m_sprintToggleAutomatically;
    }
    void FirstPersonControllerComponent::SetSprintToggleAutomatically(const bool sprintToggleAutomatically)
    {
        m_sprintToggleAutomatically = sprintToggleAutomatically;
    }
    bool FirstPersonControllerComponent::GetSprintAutoToggleOutOfCrouch() const
    {
        return m_sprintAutoToggleOutOfCrouch;
    }
    void FirstPersonControllerComponent::SetSprintAutoToggleOutOfCrouch(const bool sprintAutoToggleOutOfCrouch)
    {
        m_sprintAutoToggleOutOfCrouch = sprintAutoToggleOutOfCrouch;
    }
    bool FirstPersonControllerComponent::GetSprintViaScript() const
    {
        return m_sprintViaScript;
    }
    void FirstPersonControllerComponent::SetSprintViaScript(const bool sprintViaScript)
    {
        m_sprintViaScript = sprintViaScript;
    }
    bool FirstPersonControllerComponent::GetSprintEnableDisable() const
    {
        return m_sprintEnableDisable;
    }
    void FirstPersonControllerComponent::SetSprintEnableDisable(const bool sprintEnableDisable)
    {
        m_sprintEnableDisable = sprintEnableDisable;
    }
    bool FirstPersonControllerComponent::GetCrouching() const
    {
        return m_crouching;
    }
    void FirstPersonControllerComponent::SetCrouching(const bool crouching)
    {
        m_crouching = crouching;
    }
    bool FirstPersonControllerComponent::GetCrouched() const
    {
        return m_crouched;
    }
    bool FirstPersonControllerComponent::GetStanding() const
    {
        return m_standing;
    }
    float FirstPersonControllerComponent::GetCrouchedPercentage() const
    {
        return abs(m_cameraLocalZTravelDistance) / m_crouchDistance * 100.f;
    }
    bool FirstPersonControllerComponent::GetCrouchScriptLocked() const
    {
        return m_crouchScriptLocked;
    }
    void FirstPersonControllerComponent::SetCrouchScriptLocked(const bool crouchScriptLocked)
    {
        m_crouchScriptLocked = crouchScriptLocked;
    }
    float FirstPersonControllerComponent::GetCrouchScale() const
    {
        return m_crouchScale;
    }
    void FirstPersonControllerComponent::SetCrouchScale(const float crouchScale)
    {
        m_crouchScale = crouchScale;
    }
    float FirstPersonControllerComponent::GetCrouchAccelScale() const
    {
        return m_crouchAccelScale;
    }
    void FirstPersonControllerComponent::SetCrouchAccelScale(const float crouchAccelScale)
    {
        m_crouchAccelScale = crouchAccelScale;
    }
    float FirstPersonControllerComponent::GetCrouchDistance() const
    {
        return m_crouchDistance;
    }
    void FirstPersonControllerComponent::SetCrouchDistance(const float crouchDistance)
    {
        const float maxCrouchDistance = m_capsuleHeight - 2.f * m_capsuleRadius;
        if (crouchDistance > maxCrouchDistance)
        {
            AZ_Warning(
                "First Person Controller Component",
                false,
                "Requested crouch distance (%.3f) exceeds maximum allowable based on capsule dimensions (height: %.3f, radius: %.3f). "
                "Clamping to maximum value of %.3f to maintain valid collider.",
                crouchDistance,
                m_capsuleHeight,
                m_capsuleRadius,
                maxCrouchDistance);
        }
        m_crouchDistance = AZ::GetMin(crouchDistance, maxCrouchDistance);
    }
    bool FirstPersonControllerComponent::GetCrouchingDownMove() const
    {
        return m_crouchingDownMove;
    }
    bool FirstPersonControllerComponent::GetStandingUpMove() const
    {
        return m_standingUpMove;
    }
    float FirstPersonControllerComponent::GetUncrouchHeadSphereCastOffset() const
    {
        return m_uncrouchHeadSphereCastOffset;
    }
    void FirstPersonControllerComponent::SetUncrouchHeadSphereCastOffset(const float uncrouchHeadSphereCastOffset)
    {
        m_uncrouchHeadSphereCastOffset = uncrouchHeadSphereCastOffset;
    }
    bool FirstPersonControllerComponent::GetCrouchEnableToggle() const
    {
        return m_crouchEnableToggle;
    }
    void FirstPersonControllerComponent::SetCrouchEnableToggle(const bool crouchEnableToggle)
    {
        m_crouchEnableToggle = crouchEnableToggle;
    }
    bool FirstPersonControllerComponent::GetCrouchJumpCausesStanding() const
    {
        return m_crouchJumpCausesStanding;
    }
    void FirstPersonControllerComponent::SetCrouchJumpCausesStanding(const bool crouchJumpCausesStanding)
    {
        m_crouchJumpCausesStanding = crouchJumpCausesStanding;
    }
    bool FirstPersonControllerComponent::GetCrouchPendJumps() const
    {
        return m_crouchPendJumps;
    }
    void FirstPersonControllerComponent::SetCrouchPendJumps(const bool crouchPendJumps)
    {
        m_crouchPendJumps = crouchPendJumps;
    }
    bool FirstPersonControllerComponent::GetCrouchSprintCausesStanding() const
    {
        return m_crouchSprintCausesStanding;
    }
    void FirstPersonControllerComponent::SetCrouchSprintCausesStanding(const bool crouchSprintCausesStanding)
    {
        m_crouchSprintCausesStanding = crouchSprintCausesStanding;
    }
    bool FirstPersonControllerComponent::GetCrouchPriorityWhenSprintPressed() const
    {
        return m_crouchPriorityWhenSprintPressed;
    }
    void FirstPersonControllerComponent::SetCrouchPriorityWhenSprintPressed(const bool crouchPriorityWhenSprintPressed)
    {
        m_crouchPriorityWhenSprintPressed = crouchPriorityWhenSprintPressed;
    }
    bool FirstPersonControllerComponent::GetCrouchWhenNotGrounded() const
    {
        return m_crouchWhenNotGrounded;
    }
    void FirstPersonControllerComponent::SetCrouchWhenNotGrounded(const bool crouchWhenNotGrounded)
    {
        m_crouchWhenNotGrounded = crouchWhenNotGrounded;
    }
    float FirstPersonControllerComponent::GetCrouchDownProportionalGain() const
    {
        return m_crouchDownProportionalGain;
    }
    void FirstPersonControllerComponent::SetCrouchDownProportionalGain(const float crouchDownProportionalGain)
    {
        m_crouchDownProportionalGain = crouchDownProportionalGain;
        m_crouchDownPidController.SetProportionalGain(crouchDownProportionalGain);
    }
    float FirstPersonControllerComponent::GetCrouchDownIntegralGain() const
    {
        return m_crouchDownIntegralGain;
    }
    void FirstPersonControllerComponent::SetCrouchDownIntegralGain(const float crouchDownIntegralGain)
    {
        m_crouchDownIntegralGain = crouchDownIntegralGain;
        m_crouchDownPidController.SetIntegralGain(crouchDownIntegralGain);
    }
    float FirstPersonControllerComponent::GetCrouchDownDerivativeGain() const
    {
        return m_crouchDownDerivativeGain;
    }
    void FirstPersonControllerComponent::SetCrouchDownDerivativeGain(const float crouchDownDerivativeGain)
    {
        m_crouchDownDerivativeGain = crouchDownDerivativeGain;
        m_crouchDownPidController.SetDerivativeGain(crouchDownDerivativeGain);
    }
    float FirstPersonControllerComponent::GetCrouchDownIntegralWindupLimit() const
    {
        return m_crouchDownIntegralWindupLimit;
    }
    void FirstPersonControllerComponent::SetCrouchDownIntegralWindupLimit(const float crouchDownIntegralWindupLimit)
    {
        m_crouchDownIntegralWindupLimit = crouchDownIntegralWindupLimit;
        m_crouchDownPidController.SetIntegralWindupLimit(crouchDownIntegralWindupLimit);
    }
    float FirstPersonControllerComponent::GetCrouchDownDerivativeFilterAlpha() const
    {
        return m_crouchDownDerivativeFilterAlpha;
    }
    void FirstPersonControllerComponent::SetCrouchDownDerivativeFilterAlpha(const float crouchDownDerivativeFilterAlpha)
    {
        m_crouchDownDerivativeFilterAlpha = crouchDownDerivativeFilterAlpha;
        m_crouchDownPidController.SetDerivativeFilterAlpha(crouchDownDerivativeFilterAlpha);
    }
    PidController<float>::DerivativeCalculationMode FirstPersonControllerComponent::GetCrouchDownDerivativeMode() const
    {
        return m_crouchDownDerivativeMode;
    }
    void FirstPersonControllerComponent::SetCrouchDownDerivativeMode(
        const PidController<float>::DerivativeCalculationMode& crouchDownDerivativeMode)
    {
        m_crouchDownDerivativeMode = crouchDownDerivativeMode;
        m_crouchDownPidController.SetDerivativeMode(crouchDownDerivativeMode);
        m_crouchDownPidController.Reset();
    }
    float FirstPersonControllerComponent::GetStandUpProportionalGain() const
    {
        return m_standUpProportionalGain;
    }
    void FirstPersonControllerComponent::SetStandUpProportionalGain(const float standUpProportionalGain)
    {
        m_standUpProportionalGain = standUpProportionalGain;
        m_standUpPidController.SetProportionalGain(standUpProportionalGain);
    }
    float FirstPersonControllerComponent::GetStandUpIntegralGain() const
    {
        return m_standUpIntegralGain;
    }
    void FirstPersonControllerComponent::SetStandUpIntegralGain(const float standUpIntegralGain)
    {
        m_standUpIntegralGain = standUpIntegralGain;
        m_standUpPidController.SetIntegralGain(standUpIntegralGain);
    }
    float FirstPersonControllerComponent::GetStandUpDerivativeGain() const
    {
        return m_standUpDerivativeGain;
    }
    void FirstPersonControllerComponent::SetStandUpDerivativeGain(const float standUpDerivativeGain)
    {
        m_standUpDerivativeGain = standUpDerivativeGain;
        m_standUpPidController.SetDerivativeGain(standUpDerivativeGain);
    }
    float FirstPersonControllerComponent::GetStandUpIntegralWindupLimit() const
    {
        return m_standUpIntegralWindupLimit;
    }
    void FirstPersonControllerComponent::SetStandUpIntegralWindupLimit(const float standUpIntegralWindupLimit)
    {
        m_standUpIntegralWindupLimit = standUpIntegralWindupLimit;
        m_standUpPidController.SetIntegralWindupLimit(standUpIntegralWindupLimit);
    }
    float FirstPersonControllerComponent::GetStandUpDerivativeFilterAlpha() const
    {
        return m_standUpDerivativeFilterAlpha;
    }
    void FirstPersonControllerComponent::SetStandUpDerivativeFilterAlpha(const float standUpDerivativeFilterAlpha)
    {
        m_standUpDerivativeFilterAlpha = standUpDerivativeFilterAlpha;
        m_standUpPidController.SetDerivativeFilterAlpha(standUpDerivativeFilterAlpha);
    }
    PidController<float>::DerivativeCalculationMode FirstPersonControllerComponent::GetStandUpDerivativeMode() const
    {
        return m_standUpDerivativeMode;
    }
    void FirstPersonControllerComponent::SetStandUpDerivativeMode(
        const PidController<float>::DerivativeCalculationMode& standUpDerivativeMode)
    {
        m_standUpDerivativeMode = standUpDerivativeMode;
        m_standUpPidController.SetDerivativeMode(standUpDerivativeMode);
        m_standUpPidController.Reset();
    }
    bool FirstPersonControllerComponent::GetEnableCameraCharacterRotation() const
    {
        return m_enableCameraCharacterRotation;
    }
    void FirstPersonControllerComponent::SetEnableCameraCharacterRotation(const bool enableCameraCharacterRotation)
    {
        m_enableCameraCharacterRotation = enableCameraCharacterRotation;
    }
    float FirstPersonControllerComponent::GetCharacterAndCameraYawSensitivity() const
    {
        return m_yawSensitivity;
    }
    void FirstPersonControllerComponent::SetCharacterAndCameraYawSensitivity(const float yawSensitivity)
    {
        m_yawSensitivity = yawSensitivity;
    }
    float FirstPersonControllerComponent::GetCameraPitchSensitivity() const
    {
        return m_pitchSensitivity;
    }
    void FirstPersonControllerComponent::SetCameraPitchSensitivity(const float pitchSensitivity)
    {
        m_pitchSensitivity = pitchSensitivity;
    }
    float FirstPersonControllerComponent::GetCameraPitchMaxAngleRadians() const
    {
        return m_cameraPitchMaxAngle;
    }
    void FirstPersonControllerComponent::SetCameraPitchMaxAngleRadians(const float cameraPitchMaxAngleRadians)
    {
        m_cameraPitchMaxAngle = cameraPitchMaxAngleRadians;
    }
    float FirstPersonControllerComponent::GetCameraPitchMaxAngleDegrees() const
    {
        return AZ::RadToDeg(m_cameraPitchMaxAngle);
    }
    void FirstPersonControllerComponent::SetCameraPitchMaxAngleDegrees(const float cameraPitchMaxAngleDegrees)
    {
        m_cameraPitchMaxAngle = AZ::DegToRad(cameraPitchMaxAngleDegrees);
    }
    float FirstPersonControllerComponent::GetCameraPitchMinAngleRadians() const
    {
        return m_cameraPitchMinAngle;
    }
    void FirstPersonControllerComponent::SetCameraPitchMinAngleRadians(const float cameraPitchMinAngleRadians)
    {
        m_cameraPitchMinAngle = cameraPitchMinAngleRadians;
    }
    float FirstPersonControllerComponent::GetCameraPitchMinAngleDegrees() const
    {
        return AZ::RadToDeg(m_cameraPitchMinAngle);
    }
    void FirstPersonControllerComponent::SetCameraPitchMinAngleDegrees(const float cameraPitchMinAngleDegrees)
    {
        m_cameraPitchMinAngle = AZ::DegToRad(cameraPitchMinAngleDegrees);
    }
    float FirstPersonControllerComponent::GetCameraRotationDampFactor() const
    {
        return m_rotationDamp;
    }
    void FirstPersonControllerComponent::SetCameraRotationDampFactor(const float rotationDamp)
    {
        m_rotationDamp = rotationDamp;
    }
    AZ::TransformInterface* FirstPersonControllerComponent::GetCharacterTransformInterfacePtr() const
    {
        return GetEntity()->GetTransform();
    }
    AZ::Transform FirstPersonControllerComponent::GetCharacterTransform() const
    {
        return GetEntity()->GetTransform()->GetWorldTM();
    }
    void FirstPersonControllerComponent::SetCharacterTransform(const AZ::Transform& characterTransform)
    {
        GetEntity()->GetTransform()->SetWorldTM(characterTransform);
    }
    AZ::Vector3 FirstPersonControllerComponent::GetCharacterWorldTranslation() const
    {
        return GetEntity()->GetTransform()->GetWorldTM().GetTranslation();
    }
    void FirstPersonControllerComponent::SetCharacterWorldTranslation(const AZ::Vector3& characterWorldTranslation)
    {
        GetEntity()->GetTransform()->SetWorldTranslation(characterWorldTranslation);
    }
    void FirstPersonControllerComponent::UpdateCharacterAndCameraYaw(
        const float characterAndCameraYawAngle, const bool updateCharacterAndCameraYawConsidersInput)
    {
        m_updateCharacterAndCameraYawConsidersInput = updateCharacterAndCameraYawConsidersInput;
        m_cameraRotationAnglesDelta.SetZ(m_cameraRotationAnglesDelta.GetZ() + characterAndCameraYawAngle);
        m_rotatingYawViaScriptGamepad = true;
    }
    void FirstPersonControllerComponent::UpdateCameraPitch(const float cameraPitchAngleDelta, const bool updateCameraPitchConsidersInput)
    {
        m_updateCameraPitchConsidersInput = updateCameraPitchConsidersInput;
        m_cameraRotationAnglesDelta.SetX(m_cameraRotationAnglesDelta.GetX() + cameraPitchAngleDelta);
        m_rotatingPitchViaScriptGamepad = true;
    }
    float FirstPersonControllerComponent::GetHeading() const
    {
        return m_currentHeading;
    }
    void FirstPersonControllerComponent::SetHeadingForTick(const float currentHeading)
    {
        m_currentHeading = currentHeading;
        m_scriptSetCurrentHeadingTick = true;
    }
    float FirstPersonControllerComponent::GetPitch() const
    {
        return m_cameraPitch;
    }
    float FirstPersonControllerComponent::GetYaw() const
    {
        return m_cameraYaw;
    }
    AZ::Vector3 FirstPersonControllerComponent::GetLookDirection() const
    {
        const AZ::Vector3 characterRight = GetEntity()->GetTransform()->GetWorldTM().GetBasisX();
        AZ::Quaternion rotation = AZ::Quaternion::CreateFromAxisAngle(characterRight, m_cameraPitch - AZ::Constants::HalfPi);
#ifdef NETWORKFPC
        if (m_networkFPCEnabled)
            rotation = AZ::Quaternion::CreateFromAxisAngle(characterRight, m_networkFPCObject->GetHeadPitch() - AZ::Constants::HalfPi);
#endif
        return AZ::Transform::CreateFromQuaternion(rotation).TransformVector(m_sphereCastsAxisDirectionPose);
    }
    bool FirstPersonControllerComponent::GetIsAutonomousClient() const
    {
        return m_isAutonomousClient;
    }
    void FirstPersonControllerComponent::SetIsAutonomousClient(const bool isAutonomousClient)
    {
        m_isAutonomousClient = isAutonomousClient;
    }
    bool FirstPersonControllerComponent::GetIsServer() const
    {
        return m_isServer;
    }
    void FirstPersonControllerComponent::SetIsServer(const bool isServer)
    {
        m_isServer = isServer;
    }
    bool FirstPersonControllerComponent::GetIsHost() const
    {
        return m_isHost;
    }
    void FirstPersonControllerComponent::SetIsHost(const bool isHost)
    {
        m_isHost = isHost;
    }
    bool FirstPersonControllerComponent::GetIsNetBot() const
    {
        return m_isNetBot;
    }
    void FirstPersonControllerComponent::SetIsNetBot(const bool isNetBot)
    {
        m_isNetBot = isNetBot;
    }
#ifdef NETWORKFPC
    AZStd::string FirstPersonControllerComponent::GetStringNetEntityIdById(const AZ::EntityId& entityId)
    {
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        const Multiplayer::NetEntityId netEntityId = networkEntityManager->GetNetEntityIdById(entityId);
        const AZStd::string netEntityIdStr = AZStd::to_string(netEntityId);
        return netEntityIdStr;
    }
    Multiplayer::NetEntityId FirstPersonControllerComponent::GetNetEntityIdById(const AZ::EntityId& entityId)
    {
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        const Multiplayer::NetEntityId netEntityId = networkEntityManager->GetNetEntityIdById(entityId);
        return netEntityId;
    }
    AZ::EntityId FirstPersonControllerComponent::GetEntityIdByNetId(const Multiplayer::NetEntityId& netEntityId)
    {
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        const Multiplayer::ConstNetworkEntityHandle entity = networkEntityManager->GetEntity(netEntityId);
        if (entity)
            return entity.GetEntity()->GetId();
        else
            return AZ::EntityId(AZ::EntityId::InvalidEntityId);
    }
    AZ::EntityId FirstPersonControllerComponent::GetEntityIdByStringNetId(const AZStd::string& strNetEntityId)
    {
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        const Multiplayer::ConstNetworkEntityHandle entity =
            networkEntityManager->GetEntity(static_cast<Multiplayer::NetEntityId>(AZStd::stoull(strNetEntityId)));
        if (entity)
            return entity.GetEntity()->GetId();
        else
            return AZ::EntityId(AZ::EntityId::InvalidEntityId);
    }
#endif
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetPlayerEntityIdsOnServer()
    {
        AZ::EBusAggregateResults<AZ::EntityId> characterEntityIds;
        FirstPersonControllerComponentRequestBus::BroadcastResult(
            characterEntityIds, &FirstPersonControllerComponentRequestBus::Events::GetCharacterEntityId);
        bool checkedIfServerOrHost = false;
        m_playerEntityIdsOnServer.clear();
        for (const AZ::EntityId characterEntityId : characterEntityIds.values)
        {
            if (!checkedIfServerOrHost)
            {
                bool isServerOrHost = true;
                FirstPersonControllerComponentRequestBus::EventResult(
                    isServerOrHost, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsServer);
                if (!isServerOrHost)
                    FirstPersonControllerComponentRequestBus::EventResult(
                        isServerOrHost, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsHost);
                if (!isServerOrHost)
                    AZ_Warning(
                        "FirstPersonControllerComponent",
                        false,
                        "GetPlayerEntityIdsOnServer() called from a client, this method will only work reliably on a server or host.");
                checkedIfServerOrHost = true;
            }
            bool isNetBot = true;
            FirstPersonControllerComponentRequestBus::EventResult(
                isNetBot, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsNetBot);
            // If the character EntityId isn't a bot then add it to the vector
            if (!isNetBot)
                m_playerEntityIdsOnServer.push_back(characterEntityId);
        }
        // Return the vector of all player EntityIds
        return m_playerEntityIdsOnServer;
    }
    AZStd::vector<AZStd::string> FirstPersonControllerComponent::GetPlayerStringNetEntityIdsOnServer()
    {
        m_playerStringNetEntityIds.clear();
#if AZ_TRAIT_SERVER
        GetPlayerEntityIdsOnServer();
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        for (const AZ::EntityId playerEntityId : m_playerEntityIdsOnServer)
            m_playerStringNetEntityIds.push_back(AZStd::to_string(networkEntityManager->GetNetEntityIdById(playerEntityId)));
#endif
        return m_playerStringNetEntityIds;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetNetBotEntityIdsOnServer()
    {
        AZ::EBusAggregateResults<AZ::EntityId> characterEntityIds;
        FirstPersonControllerComponentRequestBus::BroadcastResult(
            characterEntityIds, &FirstPersonControllerComponentRequestBus::Events::GetCharacterEntityId);
        bool checkedIfServerOrHost = false;
        m_netBotEntityIdsOnServer.clear();
        for (const AZ::EntityId characterEntityId : characterEntityIds.values)
        {
            if (!checkedIfServerOrHost)
            {
                bool isServerOrHost = true;
                FirstPersonControllerComponentRequestBus::EventResult(
                    isServerOrHost, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsServer);
                if (!isServerOrHost)
                    FirstPersonControllerComponentRequestBus::EventResult(
                        isServerOrHost, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsHost);
                if (!isServerOrHost)
                    AZ_Warning(
                        "FirstPersonControllerComponent",
                        false,
                        "GetNetBotEntityIdsOnServer() called from a client, this method will only work reliably on a server or host.");
                checkedIfServerOrHost = true;
            }
            bool isNetBot = false;
            FirstPersonControllerComponentRequestBus::EventResult(
                isNetBot, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsNetBot);
            // If the character EntityId is a bot then add it to the vector
            if (isNetBot)
                m_netBotEntityIdsOnServer.push_back(characterEntityId);
        }
        // Return the vector of all network bot/NPC EntityIds
        return m_netBotEntityIdsOnServer;
    }
    AZStd::vector<AZStd::string> FirstPersonControllerComponent::GetBotStringNetEntityIdsOnServer()
    {
        m_botStringNetEntityIds.clear();
#if AZ_TRAIT_SERVER
        GetNetBotEntityIdsOnServer();
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        for (const AZ::EntityId netBotEntityId : m_netBotEntityIdsOnServer)
            m_botStringNetEntityIds.push_back(AZStd::to_string(networkEntityManager->GetNetEntityIdById(netBotEntityId)));
#endif
        return m_botStringNetEntityIds;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetOtherPlayerEntityIds() const
    {
        return m_otherPlayerEntityIds;
    }
    AZStd::vector<AZ::EntityId> FirstPersonControllerComponent::GetNetBotEntityIds() const
    {
        return m_netBotEntityIds;
    }
    AZStd::vector<AZStd::string> FirstPersonControllerComponent::GetPlayerNetEntityIdStrings()
    {
        return m_playerStringNetEntityIds;
    }
    AZStd::vector<AZStd::string> FirstPersonControllerComponent::GetBotNetEntityIdStrings()
    {
        return m_botStringNetEntityIds;
    }
    AZ::EntityId FirstPersonControllerComponent::GetAutonomousClientOrHostEntityId()
    {
        AZ::EBusAggregateResults<AZ::EntityId> characterEntityIds;
        FirstPersonControllerComponentRequestBus::BroadcastResult(
            characterEntityIds, &FirstPersonControllerComponentRequestBus::Events::GetCharacterEntityId);
        for (const AZ::EntityId characterEntityId : characterEntityIds.values)
        {
            bool isAutonomousClient = false;
            FirstPersonControllerComponentRequestBus::EventResult(
                isAutonomousClient, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsAutonomousClient);
            if (!isAutonomousClient)
                FirstPersonControllerComponentRequestBus::EventResult(
                    isAutonomousClient, characterEntityId, &FirstPersonControllerComponentRequestBus::Events::GetIsHost);
            // If the autnomous client was found then return its EntityId
            if (isAutonomousClient)
                return characterEntityId;
        }
        // If no autonomous client entity was found then return an invalid EntityId
        return AZ::EntityId(AZ::EntityId::InvalidEntityId);
    }
    bool FirstPersonControllerComponent::GetIsUsingHost()
    {
        const AZ::EntityId characterEntityId = GetAutonomousClientOrHostEntityId();
        if (characterEntityId.IsValid())
        {
            bool isHost = false;
            FirstPersonController::FirstPersonControllerComponentRequestBus::EventResult(
                isHost, characterEntityId, &FirstPersonController::FirstPersonControllerComponentRequests::GetIsHost);
            return isHost;
        }
        return false;
    }
    bool FirstPersonControllerComponent::GetNetworkFPCAllowActionInputs() const
    {
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            return m_networkFPCControllerObject->m_allowActionInputs;
        else
#endif
            return true;
    }
    void FirstPersonControllerComponent::SetNetworkFPCAllowActionInputs([[maybe_unused]] const bool allowActionInputs)
    {
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->m_allowActionInputs = allowActionInputs;
#endif
    }
    bool FirstPersonControllerComponent::GetNetworkFPCAllowRotationInputs() const
    {
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            return m_networkFPCControllerObject->m_allowRotationInputs;
        else
#endif
            return true;
    }
    void FirstPersonControllerComponent::SetNetworkFPCAllowRotationInputs([[maybe_unused]] const bool allowRotationInputs)
    {
#ifdef NETWORKFPC
        if (m_networkFPCControllerObject != nullptr)
            m_networkFPCControllerObject->m_allowRotationInputs = allowRotationInputs;
#endif
    }
    AZ::TimeMs FirstPersonControllerComponent::GetNetworkFPCHostTimeMs() const
    {
        AZ::TimeMs time = AZ::Time::ZeroTimeMs;
#ifdef NETWORKFPC
        NetworkFPCControllerRequestBus::BroadcastResult(time, &NetworkFPCControllerRequestBus::Events::GetHostTimeMs);
#endif
        return time;
    }
    bool FirstPersonControllerComponent::GetLocallyEnableNetworkFPC() const
    {
        return m_networkFPCEnabled;
    }
    void FirstPersonControllerComponent::SetLocallyEnableNetworkFPC(const bool networkFPCEnabled)
    {
        m_networkFPCEnabled = networkFPCEnabled;
#ifdef NETWORKFPC
        NetworkFPCControllerRequestBus::Event(GetEntityId(), &NetworkFPCControllerRequestBus::Events::SetEnabled, m_networkFPCEnabled);
#endif
    }
    bool FirstPersonControllerComponent::GetIsNetworkingActive()
    {
#ifdef NETWORKFPC
        return Multiplayer::NetEntityId() != Multiplayer::InvalidNetEntityId;
#else
        return false;
#endif
    }
    bool FirstPersonControllerComponent::GetIsInEditor()
    {
        AZ::ApplicationTypeQuery applicationType;
        if (auto componentApplicationRequests = AZ::Interface<AZ::ComponentApplicationRequests>::Get();
            componentApplicationRequests != nullptr)
        {
            componentApplicationRequests->QueryApplicationType(applicationType);
        }

        return applicationType.IsEditor();
    }
    void FirstPersonControllerComponent::IgnoreInputs(const bool ignoreInputs)
    {
        if (ignoreInputs)
        {
            InputEventNotificationBus::MultiHandler::BusDisconnect();
            InputChannelEventListener::Disconnect();
        }
        else
        {
            InputChannelEventListener::Connect();
            AssignConnectInputEvents();
        }
    }
    void FirstPersonControllerComponent::IsAutonomousSoConnect()
    {
        AZ::TickBus::Handler::BusConnect();
        InputChannelEventListener::Connect();
        Camera::CameraNotificationBus::Handler::BusConnect();
        const bool addVelocityForTimestepVsTick = m_addVelocityForTimestepVsTick;
        SetAddVelocityForTimestepVsTick(addVelocityForTimestepVsTick);
    }
    void FirstPersonControllerComponent::NotAutonomousSoDisconnect()
    {
        AZ::TickBus::Handler::BusDisconnect();
        InputChannelEventListener::Disconnect();
        Camera::CameraNotificationBus::Handler::BusDisconnect();
        if (!m_isServer)
        {
            m_attachedSceneHandle = AzPhysics::InvalidSceneHandle;
            m_sceneSimulationStartHandler.Disconnect();
            m_sceneSimulationFinishHandler.Disconnect();
        }
    }
} // namespace FirstPersonController
