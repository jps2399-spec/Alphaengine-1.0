// Copyright Forgeworks Studio. Built on Unreal Engine; use is governed by the Unreal Engine EULA in LICENSE.txt.

#pragma once

#include "Engine/DeveloperSettings.h"
#include "ModelContextProtocolSettings.h"

#include "AIConnectSettings.generated.h"

/** Per-user settings for the Connect AI toolbar button (Editor Preferences > Plugins > AI Connect). */
UCLASS(config=EditorPerProjectUserSettings, meta=(DisplayName="AI Connect"))
class UAIConnectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAIConnectSettings()
	{
		CategoryName = TEXT("Plugins");
		SectionName = TEXT("AIConnect");
	}

	/** The AI client whose MCP configuration file Connect writes. "All" writes a file for every supported client. */
	UPROPERTY(Config, EditAnywhere, Category="AI Connect")
	EModelContextProtocolClientSelection Client = EModelContextProtocolClientSelection::ClaudeCode;

	/** If true, the editor connects on startup, as if you had clicked Connect AI. */
	UPROPERTY(Config, EditAnywhere, Category="AI Connect")
	bool bConnectOnStartup = false;
};
