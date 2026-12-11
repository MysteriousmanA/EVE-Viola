#pragma once

struct AppConfig;

// Resolve old display-name keys after all split and embedded sections are loaded.
void migrateNamedRegionReferences(AppConfig& config);

// Startup also supports older rules that referenced concrete windows directly.
void migrateLogicBindings(AppConfig& config);
void migrateLogicRegionReferences(AppConfig& config);
