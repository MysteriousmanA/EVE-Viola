#pragma once

#include <functional>

#include "app/activation_coordinator.h"
#include "config/app_config.h"
#include "features/quick_switch/quick_switch_service.h"
#include "features/replica/replica_controller.h"
#include "features/replica/statistics_coordinator.h"
#include "platform/native_gateway.h"
#include "platform/window_catalog.h"
#include "runtime/audio_feedback_manager.h"
#include "runtime/runtime_policy.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/account_switch_controller.h"
#include "ui/color_logic_coordinator.h"
#include "ui/configuration_persistence_coordinator.h"
#include "ui/region_capture_controller.h"
#include "ui/replica_lifecycle_coordinator.h"
#include "ui/replica_restore_coordinator.h"

// One graph per window. Declare dependencies before their consumers so that
// references stay valid through teardown. The gateway belongs to the caller.
struct ApplicationServices final {
    ApplicationServices(NativeGateway& native, QString directory, QWidget& host,
        RegionCaptureController::Message message, std::function<void()> applyPolicy);

    void restoreWorkspace(bool rebuild);

    NativeGateway& gateway;
    WindowCatalog& catalog;
    AppConfig config;
    RuntimePolicy policy;
    ActivationCoordinator activation;
    StatisticsCoordinator statistics;
    AudioFeedbackManager audio;
    WindowColorLogicRuntime colorRuntime;
    ReplicaController replicas;
    ConfigurationPersistenceCoordinator persistence;
    QuickSwitchService shortcuts;
    ReplicaLifecycleCoordinator workspace;
    ReplicaRestoreCoordinator restore;
    ColorLogicCoordinator colorLogic;
    AccountSwitchController accounts;
    RegionCaptureController capture;
};
