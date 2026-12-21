// Copyright Forgeworks Studio. Built on Unreal Engine; use is governed by the Unreal Engine EULA in LICENSE.txt.

#include "AIConnectSettings.h"

#include "IModelContextProtocolModule.h"
#include "ModelContextProtocolClientConfig.h"
#include "ModelContextProtocolServer.h"
#include "ModelContextProtocolSettings.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "ISettingsModule.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "AIConnect"

DEFINE_LOG_CATEGORY_STATIC(LogAIConnect, Log, All);

namespace UE::AIConnect::Private
{
	const FName ToolbarMenuName("LevelEditor.LevelEditorToolBar.User");
	const FName ToolbarSectionName("AIConnect");

	FModelContextProtocolServer* GetServer()
	{
		IModelContextProtocolModule* Module = IModelContextProtocolModule::Get();
		return Module != nullptr ? Module->GetServer() : nullptr;
	}

	bool IsConnected()
	{
		const FModelContextProtocolServer* Server = GetServer();
		return Server != nullptr && Server->IsRunning();
	}

	FText GetClientName(EModelContextProtocolClientSelection Selection)
	{
		return StaticEnum<EModelContextProtocolClientSelection>()->GetDisplayNameTextByValue(static_cast<int64>(Selection));
	}

	TOptional<EModelContextProtocolClient> ToClient(EModelContextProtocolClientSelection Selection)
	{
		switch (Selection)
		{
		case EModelContextProtocolClientSelection::ClaudeCode: return EModelContextProtocolClient::ClaudeCode;
		case EModelContextProtocolClientSelection::Codex:      return EModelContextProtocolClient::Codex;
		case EModelContextProtocolClientSelection::Cursor:     return EModelContextProtocolClient::Cursor;
		case EModelContextProtocolClientSelection::Gemini:     return EModelContextProtocolClient::Gemini;
		case EModelContextProtocolClientSelection::VSCode:     return EModelContextProtocolClient::VSCode;
		case EModelContextProtocolClientSelection::All:
		default:                                               return {};
		}
	}

	void Notify(const FText& Message, SNotificationItem::ECompletionState State)
	{
		UE_LOG(LogAIConnect, Log, TEXT("%s"), *Message.ToString());
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}
		FNotificationInfo Info(Message);
		Info.ExpireDuration = State == SNotificationItem::CS_Fail ? 8.0f : 5.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(State);
		}
	}

	/** Writes the MCP configuration for the selected client(s). Returns false if any file failed. */
	bool WriteClientConfiguration(EModelContextProtocolClientSelection Selection, uint32 Port, const FString& UrlPath, FText& OutMessage)
	{
		using namespace UE::ModelContextProtocol::ClientConfiguration;

		if (Selection == EModelContextProtocolClientSelection::All)
		{
			const int32 ClientCount = static_cast<int32>(EModelContextProtocolClient::Count);
			const int32 Written = WriteAll(Port, UrlPath);
			FString Root = FPaths::ConvertRelativePathToFull(GetRootDirectory());
			FPaths::NormalizeFilename(Root);
			OutMessage = FText::Format(LOCTEXT("WroteAll", "Wrote {0} of {1} AI client configurations under {2}."), FText::AsNumber(Written), FText::AsNumber(ClientCount), FText::FromString(Root));
			return Written == ClientCount;
		}

		const TOptional<EModelContextProtocolClient> Client = ToClient(Selection);
		if (!Client.IsSet())
		{
			OutMessage = LOCTEXT("NoClient", "Choose an AI client in the Connect AI menu.");
			return false;
		}

		FString FilePath = FPaths::ConvertRelativePathToFull(GetFilePath(Client.GetValue()));
		FPaths::NormalizeFilename(FilePath);
		const bool bWritten = Write(Client.GetValue(), Port, UrlPath);
		OutMessage = bWritten
			? FText::Format(LOCTEXT("WroteOne", "{0} configuration written to {1}. Start {0} in {2} to use the editor."), GetClientName(Selection), FText::FromString(FilePath), FText::FromString(FPaths::GetPath(FilePath)))
			: FText::Format(LOCTEXT("WriteFailed", "Could not write the {0} configuration to {1}. See the Output Log."), GetClientName(Selection), FText::FromString(FilePath));
		return bWritten;
	}
}

class FAIConnectModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FAIConnectModule::RegisterMenus));

		if (GetDefault<UAIConnectSettings>()->bConnectOnStartup && !IsRunningCommandlet())
		{
			Connect(/*bNotify*/ false);
		}
	}

	virtual void ShutdownModule() override
	{
		if (UObjectInitialized())
		{
			UToolMenus::UnRegisterStartupCallback(this);
			UToolMenus::UnregisterOwner(this);
		}
	}

private:
	void RegisterMenus()
	{
		using namespace UE::AIConnect::Private;

		FToolMenuOwnerScoped OwnerScoped(this);
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu(ToolbarMenuName);
		FToolMenuSection& Section = Toolbar->FindOrAddSection(ToolbarSectionName);

		// The main button connects or disconnects in one click; the arrow beside it holds the options.
		FToolMenuEntry ConnectButton = FToolMenuEntry::InitToolBarButton(
			TEXT("AIConnect.Toggle"),
			FUIAction(FExecuteAction::CreateRaw(this, &FAIConnectModule::ToggleConnection)),
			TAttribute<FText>::CreateLambda([]()
			{
				return IsConnected() ? LOCTEXT("ConnectedLabel", "AI Connected") : LOCTEXT("ConnectLabel", "Connect AI");
			}),
			TAttribute<FText>::CreateLambda([]()
			{
				if (const FModelContextProtocolServer* Server = GetServer(); Server != nullptr && Server->IsRunning())
				{
					return FText::Format(LOCTEXT("ConnectedTooltip", "AI clients can reach this editor at {0}. Click to disconnect."), FText::FromString(Server->GetUrl()));
				}
				return FText::Format(LOCTEXT("ConnectTooltip", "Start the editor's MCP server and write the {0} configuration, so that AI models can work with this editor."), GetClientName(GetDefault<UAIConnectSettings>()->Client));
			}),
			TAttribute<FSlateIcon>::CreateLambda([]()
			{
				return FSlateIcon(FAppStyle::GetAppStyleSetName(), IsConnected() ? "Icons.Link" : "Icons.Unlink");
			}));
		ConnectButton.StyleNameOverride = "CalloutToolbar";
		Section.AddEntry(ConnectButton);

		FToolMenuEntry OptionsCombo = FToolMenuEntry::InitComboButton(
			TEXT("AIConnect.Options"),
			FUIAction(),
			FNewToolMenuDelegate::CreateRaw(this, &FAIConnectModule::FillOptionsMenu),
			LOCTEXT("OptionsLabel", "AI Connect Options"),
			LOCTEXT("OptionsTooltip", "Choose the AI client, copy the server address or open the settings."),
			FSlateIcon(),
			/*bInSimpleComboBox*/ true);
		OptionsCombo.StyleNameOverride = "CalloutToolbar";
		Section.AddEntry(OptionsCombo);
	}

	void FillOptionsMenu(UToolMenu* Menu)
	{
		using namespace UE::AIConnect::Private;

		FToolMenuSection& ClientSection = Menu->AddSection("Client", LOCTEXT("ClientSection", "AI Client"));
		const UEnum* ClientEnum = StaticEnum<EModelContextProtocolClientSelection>();
		for (int32 Index = 0; Index < ClientEnum->NumEnums() - 1; ++Index) // The last entry is the generated _MAX.
		{
			const EModelContextProtocolClientSelection Selection = static_cast<EModelContextProtocolClientSelection>(ClientEnum->GetValueByIndex(Index));
			ClientSection.AddMenuEntry(
				FName(ClientEnum->GetNameStringByIndex(Index)),
				GetClientName(Selection),
				FText::Format(LOCTEXT("ChooseClientTooltip", "Write the MCP configuration for {0} when connecting."), GetClientName(Selection)),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateRaw(this, &FAIConnectModule::SetClient, Selection),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([Selection]() { return GetDefault<UAIConnectSettings>()->Client == Selection; })),
				EUserInterfaceActionType::RadioButton);
		}

		FToolMenuSection& ConnectionSection = Menu->AddSection("Connection", LOCTEXT("ConnectionSection", "Connection"));
		ConnectionSection.AddMenuEntry(
			TEXT("CopyUrl"),
			LOCTEXT("CopyUrl", "Copy Server URL"),
			LOCTEXT("CopyUrlTooltip", "Copy the MCP server address, for AI clients that you configure by hand."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Clipboard"),
			FUIAction(
				FExecuteAction::CreateLambda([]()
				{
					if (const FModelContextProtocolServer* Server = GetServer())
					{
						FPlatformApplicationMisc::ClipboardCopy(*Server->GetUrl());
					}
				}),
				FCanExecuteAction::CreateStatic(&IsConnected)));
		ConnectionSection.AddMenuEntry(
			TEXT("OpenConfigFolder"),
			LOCTEXT("OpenConfigFolder", "Open Client Folder"),
			LOCTEXT("OpenConfigFolderTooltip", "Open the folder that holds the AI client configuration. Start your AI client there."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.FolderOpen"),
			FUIAction(FExecuteAction::CreateLambda([]()
			{
				const FString Root = FPaths::ConvertRelativePathToFull(UE::ModelContextProtocol::ClientConfiguration::GetRootDirectory());
				FPlatformProcess::ExploreFolder(*Root);
			})));

		FToolMenuSection& SettingsSection = Menu->AddSection("Settings", LOCTEXT("SettingsSection", "Settings"));
		SettingsSection.AddMenuEntry(
			TEXT("AIConnectSettings"),
			LOCTEXT("AIConnectSettings", "AI Connect Settings..."),
			LOCTEXT("AIConnectSettingsTooltip", "Choose whether the editor connects on startup."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Settings"),
			FUIAction(FExecuteAction::CreateStatic(&FAIConnectModule::ShowSettings, static_cast<const UDeveloperSettings*>(GetDefault<UAIConnectSettings>()))));
		SettingsSection.AddMenuEntry(
			TEXT("McpSettings"),
			LOCTEXT("McpSettings", "MCP Server Settings..."),
			LOCTEXT("McpSettingsTooltip", "Change the MCP server's port, URL path, instructions and tools."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Settings"),
			FUIAction(FExecuteAction::CreateStatic(&FAIConnectModule::ShowSettings, static_cast<const UDeveloperSettings*>(GetDefault<UModelContextProtocolSettings>()))));
	}

	static void ShowSettings(const UDeveloperSettings* Settings)
	{
		if (ISettingsModule* SettingsModule = FModuleManager::GetModulePtr<ISettingsModule>("Settings"))
		{
			SettingsModule->ShowViewer(Settings->GetContainerName(), Settings->GetCategoryName(), Settings->GetSectionName());
		}
	}

	void SetClient(EModelContextProtocolClientSelection Selection)
	{
		UAIConnectSettings* Settings = GetMutableDefault<UAIConnectSettings>();
		if (Settings->Client == Selection)
		{
			return;
		}
		Settings->Client = Selection;
		Settings->SaveConfig();

		// Already connected: write the newly chosen client's file at once.
		if (const FModelContextProtocolServer* Server = UE::AIConnect::Private::GetServer(); Server != nullptr && Server->IsRunning())
		{
			FText Message;
			const bool bWritten = UE::AIConnect::Private::WriteClientConfiguration(Selection, Server->GetPort(), Server->GetUrlPath(), Message);
			UE::AIConnect::Private::Notify(Message, bWritten ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	void ToggleConnection()
	{
		if (UE::AIConnect::Private::IsConnected())
		{
			Disconnect();
		}
		else
		{
			Connect(/*bNotify*/ true);
		}
	}

	void Connect(bool bNotify)
	{
		using namespace UE::AIConnect::Private;

		IModelContextProtocolModule* Module = IModelContextProtocolModule::Get();
		if (Module == nullptr)
		{
			Notify(LOCTEXT("NoMcpModule", "The Unreal MCP plugin is not loaded. Enable it in Edit > Plugins, then restart the editor."), SNotificationItem::CS_Fail);
			return;
		}

		const uint32 Port = UE::ModelContextProtocol::GetServerPortNumber();
		const FString UrlPath = UE::ModelContextProtocol::GetServerUrlPath();
		if (!IsConnected())
		{
			Module->StartServer(Port, UrlPath);
		}

		const FModelContextProtocolServer* Server = GetServer();
		if (Server == nullptr || !Server->IsRunning())
		{
			// The MCP module logs the HTTP error (most often: the port is in use).
			Notify(FText::Format(LOCTEXT("StartFailed", "Could not start the MCP server on port {0}. The port may be in use: change it in MCP Server Settings. See the Output Log for details."), FText::AsNumber(Port, &FNumberFormattingOptions::DefaultNoGrouping())), SNotificationItem::CS_Fail);
			return;
		}

		FText Message;
		const bool bWritten = WriteClientConfiguration(GetDefault<UAIConnectSettings>()->Client, Server->GetPort(), Server->GetUrlPath(), Message);
		UE_LOG(LogAIConnect, Log, TEXT("Connected: MCP server at %s. %s"), *Server->GetUrl(), *Message.ToString());
		if (bNotify || !bWritten)
		{
			Notify(Message, bWritten ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	void Disconnect()
	{
		if (IModelContextProtocolModule* Module = IModelContextProtocolModule::Get())
		{
			Module->StopServer();
		}
		UE::AIConnect::Private::Notify(LOCTEXT("Disconnected", "AI disconnected: the MCP server has stopped."), SNotificationItem::CS_Success);
	}
};

IMPLEMENT_MODULE(FAIConnectModule, AIConnect)

#undef LOCTEXT_NAMESPACE
