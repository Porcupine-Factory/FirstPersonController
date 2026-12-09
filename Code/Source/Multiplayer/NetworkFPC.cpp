/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <Multiplayer/NetworkFPC.h>

#include <AzCore/Component/TransformBus.h>
#include <AzCore/Serialization/SerializeContext.h>

#include <Multiplayer/Components/NetworkCharacterComponent.h>
#include <Multiplayer/Components/NetworkTransformComponent.h>

#include <AzNetworking/Framework/INetworking.h>

#include <Integration/AnimGraphComponentBus.h>
#include <Integration/AnimGraphNetworkingBus.h>
#include <Integration/AnimationBus.h>

namespace FirstPersonController
{
    AZ_CVAR(
        float,
        cl_VelocityTolerance,
        1.2f,
        nullptr,
        AZ::ConsoleFunctorFlags::Null,
        "The tolerance used for XY obstruction checks, set this to a large number to avoid false-positive checks");

    AZ_CVAR(
        float,
        cl_VelocityToleranceGravity,
        50.f,
        nullptr,
        AZ::ConsoleFunctorFlags::Null,
        "The tolerance used for ground obstruction checks, set this to a large number to avoid false-positive checks");

    using namespace StartingPointInput;

    void NetworkFPC::Reflect(AZ::ReflectContext* context)
    {
        AZ::SerializeContext* serializeContext = azrtti_cast<AZ::SerializeContext*>(context);
        if (serializeContext)
            serializeContext->Class<NetworkFPC, NetworkFPCBase>()->Version(1);

        if (auto bc = azrtti_cast<AZ::BehaviorContext*>(context))
        {
            bc->EBus<NetworkFPCControllerNotificationBus>("NetworkFPCControllerNotificationBus")
                ->Handler<NetworkFPCControllerNotificationHandler>();

            bc->EBus<NetworkFPCControllerRequestBus>("NetworkFPCControllerRequestBus")
                ->Attribute(AZ::Script::Attributes::Scope, AZ::Script::Attributes::ScopeFlags::Common)
                ->Attribute(AZ::Script::Attributes::Module, "controller")
                ->Attribute(AZ::Script::Attributes::Category, "NetworkFPC")
                ->Event("TryAddVelocityForNetworkTick", &NetworkFPCControllerRequests::GetHostTimeMs)
                ->Event("Get Host Time Ms", &NetworkFPCControllerRequests::GetHostTimeMs)
                ->Event("Get NetworkFPC Enabled", &NetworkFPCControllerRequests::GetEnabled)
                ->Event("Set NetworkFPC Enabled", &NetworkFPCControllerRequests::SetEnabled)
                ->Event("Get Interact Input Value", &NetworkFPCControllerRequests::GetInteractInputValue)
                ->Event("Get Attack Input Value", &NetworkFPCControllerRequests::GetAttackInputValue)
                ->Event("Get Block Input Value", &NetworkFPCControllerRequests::GetBlockInputValue)
                ->Event("Get Reload Input Value", &NetworkFPCControllerRequests::GetReloadInputValue)
                ->Event("Get Next Weapon Input Value", &NetworkFPCControllerRequests::GetNextWeaponInputValue)
                ->Event("Get Previous Weapon Input Value", &NetworkFPCControllerRequests::GetPrevWeaponInputValue)
                ->Event("Get Interact Event Name", &NetworkFPCControllerRequests::GetInteractEventName)
                ->Event("Set Interact Event Name", &NetworkFPCControllerRequests::SetInteractEventName)
                ->Event("Get Attack Event Name", &NetworkFPCControllerRequests::GetAttackEventName)
                ->Event("Set Attack Event Name", &NetworkFPCControllerRequests::SetAttackEventName)
                ->Event("Get Block Event Name", &NetworkFPCControllerRequests::GetBlockEventName)
                ->Event("Set Block Event Name", &NetworkFPCControllerRequests::SetBlockEventName)
                ->Event("Get Reload Event Name", &NetworkFPCControllerRequests::GetReloadEventName)
                ->Event("Set Reload Event Name", &NetworkFPCControllerRequests::SetReloadEventName)
                ->Event("Get Next Weapon Event Name", &NetworkFPCControllerRequests::GetNextWeaponEventName)
                ->Event("Set Next Weapon Event Name", &NetworkFPCControllerRequests::SetNextWeaponEventName)
                ->Event("Get Prev Weapon Event Name", &NetworkFPCControllerRequests::GetPrevWeaponEventName)
                ->Event("Set Prev Weapon Event Name", &NetworkFPCControllerRequests::SetPrevWeaponEventName);
        }

        NetworkFPCBase::Reflect(context);
    }

    NetworkFPC::NetworkFPC()
        : m_preRenderEventHandler(
              [this](float deltaTime)
              {
                  OnPreRender(deltaTime);
              })
        , m_enableNetworkAnimationChangedEvent(
              [this](bool enable)
              {
                  OnEnableNetworkAnimationChanged(enable);
              })
    {
        ;
    }

    void NetworkFPC::OnInit()
    {
    }

    void NetworkFPC::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        // Get access to the FirstPersonControllerComponent and FirstPersonExtrasComponent objects and their members
        const AZ::Entity* entity = GetEntity();
        m_firstPersonControllerObject = entity->FindComponent<FirstPersonControllerComponent>();

        // Subscribe to EnableNetworkFPC change events
        EnableNetworkAnimationAddEvent(m_enableNetworkAnimationChangedEvent);

        // Find child entity with anim graph component
        DetectAnimationChild();

        // Network animation setup
        if (!m_animationEntityId.IsValid())
            m_animationEntityId = GetEntityId();

        // Network animation setup
        SetupAnimationConnections(m_animationEntityId);

        if (GetEnableNetworkAnimation())
            GetNetBindComponent()->AddEntityPreRenderEventHandler(m_preRenderEventHandler);
    }

    void NetworkFPC::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        if (GetEnableNetworkAnimation())
            EMotionFX::Integration::ActorComponentNotificationBus::Handler::BusDisconnect();

        m_enableNetworkAnimationChangedEvent.Disconnect();
    }

    void NetworkFPC::OnEnableNetworkAnimationChanged(const bool enable)
    {
        if (enable)
        {
            // Reconnect network animation buses and handler
            SetupAnimationConnections(m_animationEntityId);

            GetNetBindComponent()->AddEntityPreRenderEventHandler(m_preRenderEventHandler);
        }
        else
        {
            // Disconnect network animation buses and handler
            EMotionFX::Integration::ActorComponentNotificationBus::Handler::BusDisconnect();
            EMotionFX::Integration::AnimGraphComponentNotificationBus::Handler::BusDisconnect();
            m_preRenderEventHandler.Disconnect();
            m_actorRequests = nullptr;
            m_networkRequests = nullptr;
            m_animationGraph = nullptr;
            m_paramIdsSet = false;
            m_walkSpeedParamId = InvalidParamIndex;
            m_sprintParamId = InvalidParamIndex;
            m_crouchToStandParamId = InvalidParamIndex;
            m_crouchParamId = InvalidParamIndex;
            m_standToCrouchParamId = InvalidParamIndex;
            m_jumpStartParamId = InvalidParamIndex;
            m_fallParamId = InvalidParamIndex;
            m_landParamId = InvalidParamIndex;
            m_groundedParamId = InvalidParamIndex;
            m_lookUpDownParamId = InvalidParamIndex;
        }
    }

    void NetworkFPC::DetectAnimationChild()
    {
        AZStd::vector<AZ::EntityId> children;
        AZ::TransformBus::EventResult(children, GetEntityId(), &AZ::TransformBus::Events::GetChildren);

        for (const AZ::EntityId& childId : children)
        {
            if (EMotionFX::Integration::AnimGraphComponentRequestBus::FindFirstHandler(childId) != nullptr)
            {
                m_animationEntityId = childId;

                // auto ca = AZ::Interface<AZ::ComponentApplicationRequests>::Get();
                // AZ_Printf(
                //     "Network FPC Component",
                //     "Animation child EntityId = %llu, Animation child entity name = %s",
                //     static_cast<AZ::u64>(m_animationEntityId),
                //     ca->FindEntity(m_animationEntityId)->GetName().c_str());

                SetupAnimationConnections(m_animationEntityId);

                m_animationChildFound = true;
                return;
            }
        }
    }

    void NetworkFPC::SetupAnimationConnections(const AZ::EntityId& targetId)
    {
        if (!GetEnableNetworkAnimation() || !targetId.IsValid())
            return;

        // Disconnect any existing connections before reconnecting
        EMotionFX::Integration::ActorComponentNotificationBus::Handler::BusDisconnect();
        EMotionFX::Integration::AnimGraphComponentNotificationBus::Handler::BusDisconnect();

        m_animationEntityId = targetId;
        m_actorRequests = EMotionFX::Integration::ActorComponentRequestBus::FindFirstHandler(m_animationEntityId);
        m_networkRequests = EMotionFX::AnimGraphComponentNetworkRequestBus::FindFirstHandler(m_animationEntityId);
        m_animationGraph = EMotionFX::Integration::AnimGraphComponentRequestBus::FindFirstHandler(m_animationEntityId);

        EMotionFX::Integration::ActorComponentNotificationBus::Handler::BusConnect(m_animationEntityId);
        EMotionFX::Integration::AnimGraphComponentNotificationBus::Handler::BusConnect(m_animationEntityId);
    }

    void NetworkFPC::OnPreRender(float deltaTime)
    {
        if (!m_animationChildFound)
            DetectAnimationChild();

        if (!GetEnableNetworkAnimation() || m_animationGraph == nullptr || m_networkRequests == nullptr)
            return;

        // Set the para Ids if they're not all currently set
        if (!m_paramIdsSet)
        {
            if (m_walkSpeedParamId == InvalidParamIndex)
                m_walkSpeedParamId = m_animationGraph->FindParameterIndex(GetWalkSpeedParamName().c_str());
            if (m_sprintParamId == InvalidParamIndex)
                m_sprintParamId = m_animationGraph->FindParameterIndex(GetSprintParamName().c_str());
            if (m_standToCrouchParamId == InvalidParamIndex)
                m_standToCrouchParamId = m_animationGraph->FindParameterIndex(GetStandToCrouchParamName().c_str());
            if (m_crouchParamId == InvalidParamIndex)
                m_crouchParamId = m_animationGraph->FindParameterIndex(GetCrouchParamName().c_str());
            if (m_crouchToStandParamId == InvalidParamIndex)
                m_crouchToStandParamId = m_animationGraph->FindParameterIndex(GetCrouchToStandParamName().c_str());
            if (m_jumpStartParamId == InvalidParamIndex)
                m_jumpStartParamId = m_animationGraph->FindParameterIndex(GetJumpStartParamName().c_str());
            if (m_fallParamId == InvalidParamIndex)
                m_fallParamId = m_animationGraph->FindParameterIndex(GetFallParamName().c_str());
            if (m_landParamId == InvalidParamIndex)
                m_landParamId = m_animationGraph->FindParameterIndex(GetLandParamName().c_str());
            if (m_groundedParamId == InvalidParamIndex)
                m_groundedParamId = m_animationGraph->FindParameterIndex(GetGroundedParamName().c_str());
            if (m_lookUpDownParamId == InvalidParamIndex)
                m_lookUpDownParamId = m_animationGraph->FindParameterIndex(GetLookUpDownParamName().c_str());
            if (m_interactParamId == InvalidParamIndex)
                m_interactParamId = m_animationGraph->FindParameterIndex(GetInteractParamName().c_str());
            if (m_attackParamId == InvalidParamIndex)
                m_attackParamId = m_animationGraph->FindParameterIndex(GetAttackParamName().c_str());
            if (m_blockParamId == InvalidParamIndex)
                m_blockParamId = m_animationGraph->FindParameterIndex(GetBlockParamName().c_str());
            if (m_reloadParamId == InvalidParamIndex)
                m_reloadParamId = m_animationGraph->FindParameterIndex(GetReloadParamName().c_str());
            if (m_nextWeaponParamId == InvalidParamIndex)
                m_nextWeaponParamId = m_animationGraph->FindParameterIndex(GetNextWeaponParamName().c_str());
            if (m_prevWeaponParamId == InvalidParamIndex)
                m_prevWeaponParamId = m_animationGraph->FindParameterIndex(GetPrevWeaponParamName().c_str());

            m_paramIdsSet = true;
            for (size_t* paramId : m_paramIds)
                if (*paramId == InvalidParamIndex)
                    m_paramIdsSet = false;
        }

        // Set the animation graph values
        if (m_paramIdsSet)
        {
            m_animationGraph->SetParameterFloat(m_walkSpeedParamId, GetCorrectedVelocityXY().GetLength());
            m_animationGraph->SetParameterBool(m_sprintParamId, GetIsSprinting());
            m_animationGraph->SetParameterBool(m_standToCrouchParamId, GetIsCrouchingDownMove());
            m_animationGraph->SetParameterBool(m_crouchToStandParamId, GetIsStandingUpMove());
            m_animationGraph->SetParameterBool(m_crouchParamId, GetIsCrouching());
            m_animationGraph->SetParameterBool(m_jumpStartParamId, GetIsJumpStarting());
            m_animationGraph->SetParameterBool(m_fallParamId, GetIsFalling());
            m_animationGraph->SetParameterBool(m_landParamId, GetIsLanding());
            m_animationGraph->SetParameterBool(m_groundedParamId, GetIsGrounded());
            m_animationGraph->SetParameterFloat(m_lookUpDownParamId, GetHeadPitch());
            m_animationGraph->SetParameterBool(m_interactParamId, GetInteractValue());
            m_animationGraph->SetParameterBool(m_attackParamId, GetAttackValue());
            m_animationGraph->SetParameterBool(m_blockParamId, GetBlockValue());
            m_animationGraph->SetParameterBool(m_reloadParamId, GetReloadValue());
            m_animationGraph->SetParameterBool(m_nextWeaponParamId, GetNextWeaponValue());
            m_animationGraph->SetParameterBool(m_prevWeaponParamId, GetPrevWeaponValue());
        }
        else
        {
            if (m_walkSpeedParamId != InvalidParamIndex)
                m_animationGraph->SetParameterFloat(m_walkSpeedParamId, GetCorrectedVelocityXY().GetLength());
            if (m_sprintParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_sprintParamId, GetIsSprinting());
            if (m_standToCrouchParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_standToCrouchParamId, GetIsCrouchingDownMove());
            if (m_crouchToStandParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_crouchToStandParamId, GetIsStandingUpMove());
            if (m_crouchParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_crouchParamId, GetIsCrouching());
            if (m_jumpStartParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_jumpStartParamId, GetIsJumpStarting());
            if (m_fallParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_fallParamId, GetIsFalling());
            if (m_landParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_landParamId, GetIsLanding());
            if (m_groundedParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_groundedParamId, GetIsGrounded());
            if (m_lookUpDownParamId != InvalidParamIndex)
                m_animationGraph->SetParameterFloat(m_lookUpDownParamId, GetHeadPitch());
            if (m_interactParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_interactParamId, GetInteractValue());
            if (m_attackParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_attackParamId, GetAttackValue());
            if (m_blockParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_blockParamId, GetBlockValue());
            if (m_reloadParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_reloadParamId, GetReloadValue());
            if (m_nextWeaponParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_nextWeaponParamId, GetNextWeaponValue());
            if (m_prevWeaponParamId != InvalidParamIndex)
                m_animationGraph->SetParameterBool(m_prevWeaponParamId, GetPrevWeaponValue());
        }

        m_networkRequests->UpdateActorExternal(deltaTime);
    }

    void NetworkFPC::OnActorInstanceCreated([[maybe_unused]] EMotionFX::ActorInstance* actorInstance)
    {
        m_actorRequests = EMotionFX::Integration::ActorComponentRequestBus::FindFirstHandler(m_animationEntityId);
    }

    void NetworkFPC::OnActorInstanceDestroyed([[maybe_unused]] EMotionFX::ActorInstance* actorInstance)
    {
        m_actorRequests = nullptr;
    }

    void NetworkFPC::OnAnimGraphInstanceCreated([[maybe_unused]] EMotionFX::AnimGraphInstance* animGraphInstance)
    {
        EMotionFX::Integration::AnimGraphComponentNotificationBus::Handler::BusDisconnect();

        if (m_actorRequests)
            m_actorRequests->EnableInstanceUpdate(false);
    }

    NetworkFPCController::NetworkFPCController(NetworkFPC& parent)
        : NetworkFPCControllerBase(parent)
        , m_enableNetworkFPCChangedEvent(
              [this](bool enable)
              {
                  OnEnableNetworkFPCChanged(enable);
              })
        , m_playerStringNetEntityIdsChangedEvent(
              [this](AZStd::vector<AZStd::string> playerStringEntityIds)
              {
                  OnPlayerStringNetEntityIdsChanged(playerStringEntityIds);
              })
        , m_botStringNetEntityIdsChangedEvent(
              [this](AZStd::vector<AZStd::string> botStringEntityIds)
              {
                  OnBotStringNetEntityIdsChanged(botStringEntityIds);
              })
    {
    }

    void NetworkFPCController::AssignConnectInputEvents()
    {
        // Disconnect prior to connecting since this may be a reassignment
        InputEventNotificationBus::MultiHandler::BusDisconnect();

        if (m_controlMap.size() != (sizeof(m_inputNames) / sizeof(AZStd::string*)))
        {
            AZ_Error("NetworkFPC Controller", false, "Number of input IDs not equal to number of input names!");
        }
        else
        {
            const AZ::u8 size = sizeof(m_firstPersonControllerObject->m_inputNames) / sizeof(AZStd::string*);

            for (AZ::u8 i = 0; i < size; ++i)
                *m_inputNames[i] = *m_firstPersonControllerObject->m_inputNames[i];

            for (auto& it_event : m_controlMap)
            {
                *(it_event.first) = StartingPointInput::InputEventNotificationId(
                    (m_inputNames[AZStd::distance(m_controlMap.begin(), m_controlMap.find(it_event.first))])->c_str());
                InputEventNotificationBus::MultiHandler::BusConnect(*(it_event.first));
            }
        }
    }

    void NetworkFPCController::OnPressed(float value)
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

        AZ::u32 eventIndex = 0;
        for (auto& it_event : m_controlMap)
        {
            if (*inputId == *(it_event.first))
            {
                m_pressedBeforeNetworkTick[eventIndex] = true;
                m_releasedBeforeNetworkTick[eventIndex] = false;
                *(it_event.second) = value;
                return;
                // print the local user ID and the input name CRC
                // AZ_Printf("Network FPC Component", "Pressed: %s", it_event.first->ToString().c_str());
            }
            eventIndex++;
        }
    }

    void NetworkFPCController::OnReleased(float value)
    {
        const InputEventNotificationId* inputId = InputEventNotificationBus::GetCurrentBusId();
        if (inputId == nullptr || *inputId == m_rotateYawEventId || *inputId == m_rotatePitchEventId)
            return;

        AZ::u32 eventIndex = 0;
        for (auto& it_event : m_controlMap)
        {
            if (*inputId == *(it_event.first))
            {
                m_releasedBeforeNetworkTick[eventIndex] = true;
                *(it_event.second) = value;
                return;
                // print the local user ID and the input name CRC
                // AZ_Printf("Network FPC Component", "Released: %s", it_event.first->ToString().c_str());
            }
            eventIndex++;
        }
    }

    void NetworkFPCController::OnHeld(float value)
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
            const bool notRecentlyGrounded = AZStd::all_of(
                m_firstPersonControllerObject->m_prevNTicksGrounded.begin(),
                m_firstPersonControllerObject->m_prevNTicksGrounded.end(),
                [](bool gnd)
                {
                    return gnd == false;
                });
            m_groundedRecently = !notRecentlyGrounded;

            if (m_firstPersonControllerObject->m_grounded || m_firstPersonControllerObject->m_coyoteTimeNoGravityActive ||
                m_groundedRecently || m_firstPersonControllerObject->m_sprintPrevValue == 0.f ||
                m_firstPersonControllerObject->m_sprintInAir)
                m_sprintValue = value;
            else
                m_sprintValue = 0.f;
        }
    }

    void NetworkFPCController::OnActivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        NetworkFPCControllerRequestBus::Handler::BusConnect(GetEntityId());

        // Subscribe to network property change events
        EnableNetworkFPCAddEvent(m_enableNetworkFPCChangedEvent);
        PlayerStringNetEntityIdsAddEvent(m_playerStringNetEntityIdsChangedEvent);
        BotStringNetEntityIdsAddEvent(m_botStringNetEntityIdsChangedEvent);

        // Get access to the FirstPersonControllerComponent and FirstPersonExtrasComponent objects and their members
        const AZ::Entity* entity = GetParent().GetEntity();
        m_firstPersonControllerObject = entity->FindComponent<FirstPersonControllerComponent>();
        m_firstPersonExtrasObject = entity->FindComponent<FirstPersonExtrasComponent>();
        m_networkFPCObject = entity->FindComponent<NetworkFPC>();
        m_firstPersonControllerObject->m_networkFPCEnabled = GetEnableNetworkFPC();
        if (m_firstPersonExtrasObject != nullptr)
            m_firstPersonExtrasObject->m_networkFPCEnabled = GetEnableNetworkFPC();

        // Set the velocity tolerance to a big number to avoid false-positive obstruction checks
        m_firstPersonControllerObject->m_velocityCloseTolerance = cl_VelocityTolerance;
        m_firstPersonControllerObject->m_velocityCloseToleranceGravity = cl_VelocityToleranceGravity;

        m_firstPersonControllerObject->IgnoreInputs(true);
        if (m_firstPersonExtrasObject != nullptr)
            m_firstPersonExtrasObject->IgnoreInputs(true);

        if (IsNetEntityRoleAutonomous())
        {
            m_autonomousNotDetermined = false;
            m_firstPersonControllerObject->IsAutonomousSoConnect();
            m_firstPersonControllerObject->m_isNetBot = false;
            if (m_firstPersonExtrasObject != nullptr)
                m_firstPersonExtrasObject->IsAutonomousSoConnect();

            m_strInteract = m_networkFPCObject->GetInteractKey();
            m_strAttack = m_networkFPCObject->GetAttackKey();
            m_strBlock = m_networkFPCObject->GetBlockKey();
            m_strReload = m_networkFPCObject->GetReloadKey();
            m_strNextWeapon = m_networkFPCObject->GetNextWeaponKey();
            m_strPrevWeapon = m_networkFPCObject->GetPrevWeaponKey();
            AssignConnectInputEvents();

            if (IsNetEntityRoleAuthority())
            {
                m_firstPersonControllerObject->m_isHost = true;
                NetworkFPCControllerNotificationBus::Broadcast(
                    &NetworkFPCControllerNotificationBus::Events::OnHostActivated, GetEntityId());
            }
            else
            {
                m_firstPersonControllerObject->m_isAutonomousClient = true;
                NetworkFPCControllerNotificationBus::Broadcast(
                    &NetworkFPCControllerNotificationBus::Events::OnAutonomousClientActivated, GetEntityId());
            }

            m_firstPersonControllerObject->m_eyeHeight = GetEyeHeight();
        }
        else
            NetworkFPCControllerNotificationBus::Broadcast(
                &NetworkFPCControllerNotificationBus::Events::OnNonAutonomousClientActivated, GetEntityId());

#if AZ_TRAIT_SERVER
        if (IsNetEntityRoleAuthority())
        {
            AZ::Interface<Multiplayer::IMultiplayer>::Get()->AddConnectionAcquiredHandler(m_connectionAcquiredHandler);
            AZ::Interface<Multiplayer::IMultiplayer>::Get()->AddEndpointDisconnectedHandler(m_endpointDisconnectedHandler);
        }
#endif
    }

    void NetworkFPCController::OnDeactivate([[maybe_unused]] Multiplayer::EntityIsMigrating entityIsMigrating)
    {
        NetworkFPCControllerRequestBus::Handler::BusDisconnect();
        InputEventNotificationBus::MultiHandler::BusDisconnect();
        m_enableNetworkFPCChangedEvent.Disconnect();
        m_playerStringNetEntityIdsChangedEvent.Disconnect();
        m_botStringNetEntityIdsChangedEvent.Disconnect();
        m_connectionAcquiredHandler.Disconnect();
        m_endpointDisconnectedHandler.Disconnect();
    }

    void NetworkFPCController::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("FirstPersonControllerService"));
    }

    void NetworkFPCController::GetDependentServices(AZ::ComponentDescriptor::DependencyArrayType& dependent)
    {
        dependent.push_back(AZ_CRC_CE("InputConfigurationService"));
        dependent.push_back(AZ_CRC_CE("FirstPersonExtrasService"));
    }

    void NetworkFPCController::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("NetworkFPCService"));
    }

    void NetworkFPCController::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("NetworkFPCService"));
        incompatible.push_back(AZ_CRC_CE("InputService"));
    }

    void NetworkFPCController::CreateInput([[maybe_unused]] Multiplayer::NetworkInput& input, [[maybe_unused]] float deltaTime)
    {
        if (m_disabled)
            return;

        NetworkFPCNetworkInput* playerInput = input.FindComponentInput<NetworkFPCNetworkInput>();

        // Register when inputs are quickly pressed and released between network ticks
        AZ::u32 eventIndex = 0;
        for (auto& it_event : m_controlMap)
        {
            if (m_pressedBeforeNetworkTick[eventIndex] && m_releasedBeforeNetworkTick[eventIndex] && *(it_event.second) == 0.f)
                *(it_event.second) = 1.f;
            else if (m_pressedBeforeNetworkTick[eventIndex] && m_releasedBeforeNetworkTick[eventIndex] && *(it_event.second) != 0.f)
            {
                *(it_event.second) = 0.f;
                m_pressedBeforeNetworkTick[eventIndex] = false;
                m_releasedBeforeNetworkTick[eventIndex] = false;
            }
            eventIndex++;
        }

        // Assign input values
        if (m_allowRotationInputs)
        {
            playerInput->m_pitch = m_pitchValue;
            playerInput->m_yaw = m_yawValue;
        }
        if (m_allowActionInputs)
        {
            playerInput->m_forward = m_forwardValue;
            playerInput->m_back = m_backValue;
            playerInput->m_left = m_leftValue;
            playerInput->m_right = m_rightValue;
            playerInput->m_sprint = m_sprintValue;
            playerInput->m_crouch = m_crouchValue;
            playerInput->m_jump = m_jumpValue;
            playerInput->m_interact = m_interactValue;
            playerInput->m_attack = m_attackValue;
            playerInput->m_block = m_blockValue;
            playerInput->m_reload = m_reloadValue;
            playerInput->m_nextWeapon = m_nextWeaponValue;
            playerInput->m_prevWeapon = m_prevWeaponValue;
        }

        playerInput->m_desiredVelocity = GetDesiredVelocity();
        playerInput->m_yawDelta = GetLookRotationDelta().GetEulerRadians().GetZ();
        playerInput->m_yawDeltaOvershoot = GetYawDeltaOvershoot();
        playerInput->m_pitchDelta = GetLookRotationDelta().GetEulerRadians().GetX();
        playerInput->m_pitchDeltaOvershoot = GetPitchDeltaOvershoot();
        playerInput->m_syncPitch = m_firstPersonControllerObject->m_cameraPitch;

        m_yawValue = 0.f;
        m_pitchValue = 0.f;

        // ResetCount is a predictable network property, it gets set on the client through correction packets
        playerInput->m_resetCount = GetNetworkTransformComponentController()->GetResetCount();
    }

    void NetworkFPCController::ProcessInput([[maybe_unused]] Multiplayer::NetworkInput& input, float deltaTime)
    {
        // If the input reset count doesn't match the state's reset count it can mean two things:
        //  1) On the server: we were reset and we are now receiving inputs from the client for an old reset count
        //  2) On the client: we were reset and we are replaying old inputs after being corrected
        // In both cases we don't want to process these inputs
        const NetworkFPCNetworkInput* playerInput = input.FindComponentInput<NetworkFPCNetworkInput>();
        if (m_disabled || playerInput->m_resetCount != GetNetworkTransformComponentController()->GetResetCount())
            return;

        // Disconnect from various buses when the NetworkFPCController is not autonomous, and only do this once
        if (m_autonomousNotDetermined)
        {
            if (IsNetEntityRoleAuthority())
            {
                m_firstPersonControllerObject->m_isServer = true;
                // Set the server's FPC EntityId to be obtained by the autonomous client
                SetServerFPCEntityId(AZ::u64(m_firstPersonControllerObject->GetEntity()));
                FirstPersonControllerComponent::GetPlayerStringNetEntityIdsOnServer();
                SetPlayerStringNetEntityIds(FirstPersonControllerComponent::m_playerStringNetEntityIds);
                FirstPersonControllerComponent::m_reacquirePlayerBotStringNetEntityIds = true;
            }

            if (!GetIsNetBot())
            {
                m_firstPersonControllerObject->m_isNetBot = false;
                m_firstPersonControllerObject->NotAutonomousSoDisconnect();
                if (m_firstPersonExtrasObject != nullptr)
                    m_firstPersonExtrasObject->NotAutonomousSoDisconnect();
            }
            else
                m_firstPersonControllerObject->m_isNetBot = true;

            if (!m_firstPersonControllerObject->m_isServer && !m_firstPersonControllerObject->m_isNetBot)
                m_disabled = true;

            m_autonomousNotDetermined = false;
        }

        // Initialize various network properties to the initial values in the First Person Controller component
        if (m_init && (m_firstPersonControllerObject->m_isServer || m_firstPersonControllerObject->m_isHost))
        {
            m_init = false;
            SetTopWalkSpeed(m_firstPersonControllerObject->m_speed);
            SetSprintMaxTime(m_firstPersonControllerObject->m_sprintMaxTime);
            SetSprintTotalCooldownTime(m_firstPersonControllerObject->m_sprintTotalCooldownTime);
            SetJumpInitialVelocity(m_firstPersonControllerObject->m_jumpInitialVelocity);
            m_firstPersonControllerObject->m_eyeHeight = GetEyeHeight();
        }

        // Assign the First Person Controller's inputs from the network inputs
        if (m_allowActionInputs)
        {
            m_firstPersonControllerObject->m_forwardValue = playerInput->m_forward;
            m_firstPersonControllerObject->m_backValue = playerInput->m_back;
            m_firstPersonControllerObject->m_leftValue = playerInput->m_left;
            m_firstPersonControllerObject->m_rightValue = playerInput->m_right;
            m_firstPersonControllerObject->m_sprintValue = playerInput->m_sprint;
            m_firstPersonControllerObject->m_crouchValue = playerInput->m_crouch;
            m_firstPersonControllerObject->m_jumpValue = playerInput->m_jump;
        }
        else
        {
            m_firstPersonControllerObject->m_forwardValue = 0.f;
            m_firstPersonControllerObject->m_backValue = 0.f;
            m_firstPersonControllerObject->m_leftValue = 0.f;
            m_firstPersonControllerObject->m_rightValue = 0.f;
            m_firstPersonControllerObject->m_sprintValue = 0.f;
            m_firstPersonControllerObject->m_crouchValue = 0.f;
            m_firstPersonControllerObject->m_jumpValue = 0.f;
        }
        if (m_allowRotationInputs)
        {
            m_firstPersonControllerObject->m_yawValue = playerInput->m_yaw;
            m_firstPersonControllerObject->m_pitchValue = playerInput->m_pitch;
        }
        else
        {
            m_firstPersonControllerObject->m_yawValue = 0.f;
            m_firstPersonControllerObject->m_pitchValue = 0.f;
        }

        // Compare the previous and current interact, attack, block, and reload values to trigger pressed and released notification events.
        // These are done here instead of inside OnPressed(...) and OnReleased(...) so the notification events can be used on the server.
        if (m_prevInteractValue == 0.f && playerInput->m_interact != 0.f && m_allowActionInputs)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnInteractPressed, playerInput->m_interact);
        else if ((m_prevInteractValue != 0.f && playerInput->m_interact == 0.f) || (m_prevInteractValue != 0 && !m_allowActionInputs))
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnInteractReleased, playerInput->m_interact);
        else if (playerInput->m_interact != 0.f)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnInteractHeld, playerInput->m_interact);
        if (m_prevAttackValue == 0.f && playerInput->m_attack != 0.f && m_allowActionInputs)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnAttackPressed, playerInput->m_attack);
        else if ((m_prevAttackValue != 0.f && playerInput->m_attack == 0.f) || (m_prevAttackValue != 0 && !m_allowActionInputs))
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnAttackReleased, playerInput->m_attack);
        else if (playerInput->m_attack != 0.f)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnAttackHeld, playerInput->m_attack);
        if (m_prevBlockValue == 0.f && playerInput->m_block != 0.f && m_allowActionInputs)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnBlockPressed, playerInput->m_block);
        else if ((m_prevBlockValue != 0.f && playerInput->m_block == 0.f) || (m_prevBlockValue != 0 && !m_allowActionInputs))
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnBlockReleased, playerInput->m_block);
        else if (playerInput->m_block != 0.f)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnBlockHeld, playerInput->m_block);
        if (m_prevReloadValue == 0.f && playerInput->m_reload != 0.f && m_allowActionInputs)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnReloadPressed, playerInput->m_reload);
        else if ((m_prevReloadValue != 0.f && playerInput->m_reload == 0.f) || (m_prevReloadValue != 0 && !m_allowActionInputs))
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnReloadReleased, playerInput->m_reload);
        else if (playerInput->m_reload != 0.f)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnReloadHeld, playerInput->m_reload);
        if (m_prevNextWeaponValue == 0.f && playerInput->m_nextWeapon != 0.f && m_allowActionInputs)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnNextWeaponPressed, playerInput->m_nextWeapon);
        else if ((m_prevNextWeaponValue != 0.f && playerInput->m_nextWeapon == 0.f) || (m_prevNextWeaponValue != 0 && !m_allowActionInputs))
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnNextWeaponReleased, playerInput->m_nextWeapon);
        else if (playerInput->m_nextWeapon != 0.f)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnNextWeaponHeld, playerInput->m_nextWeapon);
        if (m_prevPrevWeaponValue == 0.f && playerInput->m_prevWeapon != 0.f && m_allowActionInputs)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnPrevWeaponPressed, playerInput->m_prevWeapon);
        else if ((m_prevPrevWeaponValue != 0.f && playerInput->m_prevWeapon == 0.f) || (m_prevPrevWeaponValue != 0 && !m_allowActionInputs))
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnPrevWeaponReleased, playerInput->m_prevWeapon);
        else if (playerInput->m_prevWeapon != 0.f)
            NetworkFPCControllerNotificationBus::Event(
                GetEntityId(), &NetworkFPCControllerNotifications::OnPrevWeaponHeld, playerInput->m_prevWeapon);

        if (m_allowActionInputs)
        {
            m_prevInteractValue = playerInput->m_interact;
            m_prevAttackValue = playerInput->m_attack;
            m_prevBlockValue = playerInput->m_block;
            m_prevReloadValue = playerInput->m_reload;
            m_prevNextWeaponValue = playerInput->m_nextWeapon;
            m_prevPrevWeaponValue = playerInput->m_prevWeapon;
            SetInteractValue(m_prevInteractValue != 0.f);
            SetAttackValue(m_prevAttackValue != 0.f);
            SetBlockValue(m_prevBlockValue != 0.f);
            SetReloadValue(m_prevReloadValue != 0.f);
            SetNextWeaponValue(m_prevNextWeaponValue != 0.f);
            SetPrevWeaponValue(m_prevPrevWeaponValue != 0.f);
        }
        else
        {
            m_prevInteractValue = 0.f;
            m_prevAttackValue = 0.f;
            m_prevBlockValue = 0.f;
            m_prevReloadValue = 0.f;
            m_prevNextWeaponValue = 0.f;
            m_prevPrevWeaponValue = 0.f;
            SetInteractValue(false);
            SetAttackValue(false);
            SetBlockValue(false);
            SetReloadValue(false);
            SetNextWeaponValue(false);
            SetPrevWeaponValue(false);
        }

        if (playerInput->m_sprint != 0.f &&
            (m_firstPersonControllerObject->m_grounded || m_firstPersonControllerObject->m_coyoteTimeNoGravityActive ||
             m_groundedRecently || m_firstPersonControllerObject->m_sprintPrevValue == 0.f || m_firstPersonControllerObject->m_sprintInAir))
        {
            m_firstPersonControllerObject->m_sprintEffectiveValue = playerInput->m_sprint;
            m_firstPersonControllerObject->m_sprintAccelValue = playerInput->m_sprint * m_firstPersonControllerObject->m_sprintAccelScale;
        }
        else
        {
            m_firstPersonControllerObject->m_sprintEffectiveValue = 0.f;
            m_firstPersonControllerObject->m_sprintAccelValue = 0.f;
        }

        const bool overrideTranslationForTick = GetOverrideTranslationForTick();
        const bool overrideRotationForTick = GetOverrideRotationForTick();
        if (overrideTranslationForTick || overrideRotationForTick)
        {
            const AZ::Transform overrideTransform = GetOverrideTransform();
            if (overrideTranslationForTick && overrideRotationForTick)
            {
                AZ::TransformInterface* characterTransform = GetEntity()->GetTransform();
                if (GetApplyOverridePitchAndRollToCharacter())
                    characterTransform->SetWorldTM(overrideTransform);
                else
                {
                    characterTransform->GetWorldRotation();
                    const AZ::Vector3 newCharacterRotation = AZ::Vector3(
                        characterTransform->GetWorldRotation().GetX(),
                        characterTransform->GetWorldRotation().GetY(),
                        overrideTransform.GetEulerRadians().GetZ());
                    characterTransform->SetWorldRotation(newCharacterRotation);
                    characterTransform->SetWorldTranslation(overrideTransform.GetTranslation());
                }
                if (m_firstPersonControllerObject->m_isServer || m_firstPersonControllerObject->m_isHost)
                {
                    SetOverrideTranslationForTick(false);
                    SetOverrideRotationForTick(false);
                }
            }
            else if (overrideTranslationForTick)
            {
                GetEntity()->GetTransform()->SetWorldTranslation(overrideTransform.GetTranslation());
                if (m_firstPersonControllerObject->m_isServer || m_firstPersonControllerObject->m_isHost)
                    SetOverrideTranslationForTick(false);
            }
            // overrideRotationForTick && !overrideTranslationForTick
            else
            {
                AZ::TransformInterface* characterTransform = GetEntity()->GetTransform();
                if (GetApplyOverridePitchAndRollToCharacter())
                    characterTransform->SetWorldRotationQuaternion(overrideTransform.GetRotation());
                else
                {
                    characterTransform->GetWorldRotation();
                    const AZ::Vector3 newCharacterRotation = AZ::Vector3(
                        characterTransform->GetWorldRotation().GetX(),
                        characterTransform->GetWorldRotation().GetY(),
                        overrideTransform.GetEulerRadians().GetZ());
                    characterTransform->SetWorldRotation(newCharacterRotation);
                }
                if (m_firstPersonControllerObject->m_isServer || m_firstPersonControllerObject->m_isHost)
                    SetOverrideRotationForTick(false);
            }
#if AZ_TRAIT_SERVER
            // Increment resetCount to prevent transform interpolation
            Multiplayer::NetworkTransformComponentController* netTransform = GetNetworkTransformComponentController();
            netTransform->SetResetCount(netTransform->GetResetCount() + 1);
#endif
            if (overrideRotationForTick)
            {
                m_firstPersonControllerObject->m_currentHeading = overrideTransform.GetEulerRadians().GetZ();
                m_firstPersonControllerObject->m_cameraYaw = m_firstPersonControllerObject->m_currentHeading - playerInput->m_yawDelta;
                if (!GetApplyOverridePitchAndRollToCharacter())
                {
                    m_cameraPitch = overrideTransform.GetEulerRadians().GetX();
                    m_firstPersonControllerObject->m_cameraPitch = overrideTransform.GetEulerRadians().GetX();
                    m_firstPersonControllerObject->m_cameraRoll = overrideTransform.GetEulerRadians().GetY();
                }
                m_firstPersonControllerObject->m_networkFPCRotationSliceAccumulator = 0.f;
            }
        }

        // Set the head / camera pitch
        float angleFromZ = AZ::Vector3::CreateAxisZ().Angle(AZ::Vector3(
            0.f,
            m_firstPersonControllerObject->m_sphereCastsAxisDirectionPose.GetY(),
            m_firstPersonControllerObject->m_sphereCastsAxisDirectionPose.GetZ()));
        if (m_firstPersonControllerObject->m_sphereCastsAxisDirectionPose.GetY() < 0.f)
            angleFromZ *= -1.f;
        m_cameraPitch = AZ::GetClamp(
            m_cameraPitch + playerInput->m_pitchDelta + playerInput->m_pitchDeltaOvershoot,
            m_firstPersonControllerObject->m_cameraPitchMinAngle - angleFromZ,
            m_firstPersonControllerObject->m_cameraPitchMaxAngle - angleFromZ);
        if (m_cameraPitch != playerInput->m_syncPitch)
            m_cameraPitch = AZ::GetClamp(
                playerInput->m_syncPitch,
                m_firstPersonControllerObject->m_cameraPitchMinAngle - angleFromZ,
                m_firstPersonControllerObject->m_cameraPitchMaxAngle - angleFromZ);
        SetHeadPitch(m_cameraPitch);

        NetworkFPCControllerNotificationBus::Broadcast(
            &NetworkFPCControllerNotificationBus::Events::OnNetworkTickStart,
            deltaTime,
            m_firstPersonControllerObject->m_isServer,
            GetEntityId());

        // Set the yaw / heading
        GetEntity()->GetTransform()->RotateAroundLocalZ(playerInput->m_yawDelta + playerInput->m_yawDeltaOvershoot);

        // if (GetNetBindComponent()->IsReprocessingInput())
        //     AZ_Printf("Network FPC Component", "Reprocessing Input");

        const AZ::Vector3 newTranslation =
            GetNetworkCharacterComponentController()->TryMoveWithVelocity(playerInput->m_desiredVelocity, deltaTime);
        SetCurrentTransform(
            AZ::Transform::CreateFromQuaternionAndTranslation(GetEntity()->GetTransform()->GetWorldRotationQuaternion(), newTranslation));

        NetworkFPCControllerNotificationBus::Broadcast(
            &NetworkFPCControllerNotificationBus::Events::OnNetworkTickFinish,
            deltaTime,
            m_firstPersonControllerObject->m_isServer,
            GetEntityId());
    }

#if AZ_TRAIT_SERVER
    void NetworkFPCController::HandleObtainParentNetEntityId(
        [[maybe_unused]] AzNetworking::IConnection* invokingConnection, const AZStd::string& strNetEntityId)
    {
        const Multiplayer::NetEntityId providedNetEntityId = static_cast<Multiplayer::NetEntityId>(AZStd::stoull(strNetEntityId));
        const Multiplayer::ConstNetworkEntityHandle providedEntity = Multiplayer::GetNetworkEntityManager()->GetEntity(providedNetEntityId);
        if (providedEntity)
        {
            const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
            const AZ::EntityId parentId = providedEntity.GetEntity()->GetTransform()->GetParentId();
            const Multiplayer::NetEntityId parentNetEntityId = networkEntityManager->GetNetEntityIdById(parentId);
            const AZStd::string parentStringNetEntityId = AZStd::to_string(parentNetEntityId);
            const AZStd::string childParentStringNetEntityId = strNetEntityId + ',' + parentStringNetEntityId;
            SetChildParentStringNetEntityId(childParentStringNetEntityId);
        }
        else
            SetChildParentStringNetEntityId("");
    }

    // Connect and disconnect events
    void NetworkFPCController::OnConnectionAcquired()
    {
        FirstPersonControllerComponent::GetPlayerStringNetEntityIdsOnServer();
        SetPlayerStringNetEntityIds(FirstPersonControllerComponent::m_playerStringNetEntityIds);
        FirstPersonControllerComponent::m_reacquirePlayerBotStringNetEntityIds = true;
    }
    void NetworkFPCController::OnEndpointDisconnected()
    {
        FirstPersonControllerComponent::GetPlayerStringNetEntityIdsOnServer();
        SetPlayerStringNetEntityIds(FirstPersonControllerComponent::m_playerStringNetEntityIds);
        FirstPersonControllerComponent::m_reacquirePlayerBotStringNetEntityIds = true;
    }
#endif

    void NetworkFPCController::OnEnableNetworkFPCChanged(const bool enable)
    {
        m_disabled = !enable;
        m_firstPersonControllerObject->m_networkFPCEnabled = enable;
        if (m_firstPersonExtrasObject != nullptr)
            m_firstPersonExtrasObject->m_networkFPCEnabled = enable;
        if (!m_disabled)
        {
            m_firstPersonControllerObject->IgnoreInputs(true);
            if (m_firstPersonExtrasObject != nullptr)
                m_firstPersonExtrasObject->IgnoreInputs(true);
            AssignConnectInputEvents();
        }
        else
        {
            InputEventNotificationBus::MultiHandler::BusDisconnect();
            m_firstPersonControllerObject->AssignConnectInputEvents();
            if (m_firstPersonExtrasObject != nullptr)
                m_firstPersonExtrasObject->AssignConnectInputEvents();
        }
    }
    void NetworkFPCController::OnPlayerStringNetEntityIdsChanged(const AZStd::vector<AZStd::string>& playerStringNetEntityIds)
    {
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        m_firstPersonControllerObject->m_otherPlayerEntityIds.clear();
        for (AZStd::string playerStringNetEntityId : playerStringNetEntityIds)
        {
            const AZ::Entity* playerEntity =
                networkEntityManager->GetEntity(static_cast<Multiplayer::NetEntityId>(AZStd::stoull(playerStringNetEntityId))).GetEntity();
            if (playerEntity)
            {
                const AZ::EntityId playerEntityId = playerEntity->GetId();
                // Don't include this entity in the vector of other players' EntityIds
                if (playerEntityId != GetEntityId())
                    m_firstPersonControllerObject->m_otherPlayerEntityIds.push_back(playerEntity->GetId());
            }
        }
    }
    void NetworkFPCController::OnBotStringNetEntityIdsChanged(const AZStd::vector<AZStd::string>& botStringNetEntityIds)
    {
        const Multiplayer::INetworkEntityManager* networkEntityManager = Multiplayer::GetMultiplayer()->GetNetworkEntityManager();
        m_firstPersonControllerObject->m_netBotEntityIds.clear();
        for (AZStd::string botStringNetEntityId : botStringNetEntityIds)
        {
            const AZ::Entity* botEntity =
                networkEntityManager->GetEntity(static_cast<Multiplayer::NetEntityId>(AZStd::stoull(botStringNetEntityId))).GetEntity();
            if (botEntity)
                m_firstPersonControllerObject->m_netBotEntityIds.push_back(botEntity->GetId());
        }
    }

    // Request Bus getter and setter methods
    void NetworkFPCController::TryAddVelocityForNetworkTick(const AZ::Vector3& tryVelocity, const float deltaTime)
    {
        GetNetworkCharacterComponentController()->TryMoveWithVelocity(tryVelocity, deltaTime);
    }
    bool NetworkFPCController::GetAllowActionInputs() const
    {
        return m_allowActionInputs;
    }
    void NetworkFPCController::SetAllowActionInputs(const bool allowActionInputs)
    {
        m_allowActionInputs = allowActionInputs;
    }
    bool NetworkFPCController::GetAllowRotationInputs() const
    {
        return m_allowRotationInputs;
    }
    void NetworkFPCController::SetAllowRotationInputs(const bool allowRotationInputs)
    {
        m_allowRotationInputs = allowRotationInputs;
    }
    AZ::TimeMs NetworkFPCController::GetHostTimeMs() const
    {
        Multiplayer::INetworkTime* time = Multiplayer::GetNetworkTime();
        return time->GetHostTimeMs();
    }
    bool NetworkFPCController::GetEnabled() const
    {
        return !m_disabled;
    }
    void NetworkFPCController::SetEnabled(const bool enabled)
    {
        m_disabled = !enabled;
        m_firstPersonControllerObject->m_networkFPCEnabled = enabled;
        if (m_firstPersonExtrasObject != nullptr)
            m_firstPersonExtrasObject->m_networkFPCEnabled = enabled;
        if (!m_disabled)
        {
            m_firstPersonControllerObject->IgnoreInputs(true);
            if (m_firstPersonExtrasObject != nullptr)
                m_firstPersonExtrasObject->IgnoreInputs(true);
            AssignConnectInputEvents();
        }
        else
        {
            InputEventNotificationBus::MultiHandler::BusDisconnect();
            m_firstPersonControllerObject->AssignConnectInputEvents();
            if (m_firstPersonExtrasObject != nullptr)
                m_firstPersonExtrasObject->AssignConnectInputEvents();
        }
    }
    bool NetworkFPCController::GetIsNetEntityRoleAuthority() const
    {
        return IsNetEntityRoleAuthority();
    }
    float NetworkFPCController::GetInteractInputValue() const
    {
        return m_interactValue;
    }
    float NetworkFPCController::GetAttackInputValue() const
    {
        return m_attackValue;
    }
    float NetworkFPCController::GetBlockInputValue() const
    {
        return m_blockValue;
    }
    float NetworkFPCController::GetReloadInputValue() const
    {
        return m_reloadValue;
    }
    float NetworkFPCController::GetNextWeaponInputValue() const
    {
        return m_nextWeaponValue;
    }
    float NetworkFPCController::GetPrevWeaponInputValue() const
    {
        return m_prevWeaponValue;
    }
    AZStd::string NetworkFPCController::GetInteractEventName() const
    {
        return m_strInteract;
    }
    void NetworkFPCController::SetInteractEventName(const AZStd::string& strInteract)
    {
        m_strInteract = strInteract;
        AssignConnectInputEvents();
    }
    AZStd::string NetworkFPCController::GetAttackEventName() const
    {
        return m_strAttack;
    }
    void NetworkFPCController::SetAttackEventName(const AZStd::string& strAttack)
    {
        m_strAttack = strAttack;
        AssignConnectInputEvents();
    }
    AZStd::string NetworkFPCController::GetBlockEventName() const
    {
        return m_strBlock;
    }
    void NetworkFPCController::SetBlockEventName(const AZStd::string& strBlock)
    {
        m_strBlock = strBlock;
        AssignConnectInputEvents();
    }
    AZStd::string NetworkFPCController::GetReloadEventName() const
    {
        return m_strReload;
    }
    void NetworkFPCController::SetReloadEventName(const AZStd::string& strReload)
    {
        m_strReload = strReload;
        AssignConnectInputEvents();
    }
    AZStd::string NetworkFPCController::GetNextWeaponEventName() const
    {
        return m_strNextWeapon;
    }
    void NetworkFPCController::SetNextWeaponEventName(const AZStd::string& strNextWeapon)
    {
        m_strNextWeapon = strNextWeapon;
        AssignConnectInputEvents();
    }
    AZStd::string NetworkFPCController::GetPrevWeaponEventName() const
    {
        return m_strPrevWeapon;
    }
    void NetworkFPCController::SetPrevWeaponEventName(const AZStd::string& strPrevWeapon)
    {
        m_strPrevWeapon = strPrevWeapon;
        AssignConnectInputEvents();
    }
} // namespace FirstPersonController
