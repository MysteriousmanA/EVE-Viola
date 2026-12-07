#pragma once

struct AppConfig;

// Prepare a successfully loaded configuration before restoring its workspace.
void prepareStartupConfig(AppConfig& config);
