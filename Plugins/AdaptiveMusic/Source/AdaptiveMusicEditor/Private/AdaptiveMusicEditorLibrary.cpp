// Copyright Epic Games, Inc. All Rights Reserved.

#include "AdaptiveMusicEditorLibrary.h"

#include "AdaptiveMusicEditorLog.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "HarmonixMidi/MidiFile.h"
#include "Interfaces/MetasoundOutputFormatInterfaces.h"
#include "MetasoundBuilderBase.h"
#include "MetasoundBuilderSubsystem.h"
#include "MetasoundEditorLiteralValue.h"
#include "MetasoundEditorSubsystem.h"
#include "MetasoundFrontendDocument.h"
#include "MetasoundFrontendLiteral.h"
#include "MetasoundSource.h"
#include "Misc/PackageName.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWave.h"
#include "Subsystems/EditorAssetSubsystem.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicEditorLibrary)

DEFINE_LOG_CATEGORY(LogAdaptiveMusicEditor);

// Builds MSS_<Song> from a song asset. Keep the graph's input/output names and types in sync with the runtime
// (AdaptiveMusicSubsystem_Playback.cpp), which drives them by name.
namespace AdaptiveMusicGenerator
{
	static const TCHAR* Author = TEXT("AdaptiveMusicGenerator");

	/** Thin wrapper over the builder that collects errors instead of stopping at the first one. */
	struct FGraph
	{
		UMetaSoundBuilderBase& Builder;
		TArray<FString> Errors;

		explicit FGraph(UMetaSoundBuilderBase& InBuilder) : Builder(InBuilder) {}

		static FString ClassLabel(FName Namespace, FName Name, FName Variant)
		{
			return FString::Printf(TEXT("%s.%s.%s"), *Namespace.ToString(), *Name.ToString(), *Variant.ToString());
		}

		/** Adds a node at the highest offered major version (as the MetaSound toolset's AddNodes does). */
		FMetaSoundNodeHandle AddNode(FName Namespace, FName Name, FName Variant = NAME_None)
		{
			const FMetasoundFrontendClassName ClassName(Namespace, Name, Variant);
			int32 MajorVersion = 1;
			const TOptional<FMetasoundFrontendClass> Highest = UMetaSoundEditorSubsystem::GetConstChecked().FindOrRegisterHighestClass(ClassName);
			if (Highest.IsSet())
			{
				MajorVersion = Highest->Metadata.GetVersion().Major;
			}
			else
			{
				Errors.Add(FString::Printf(TEXT("Node class %s is not registered (is the Harmonix plugin enabled?)."), *ClassLabel(Namespace, Name, Variant)));
				return FMetaSoundNodeHandle();
			}

			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			const FMetaSoundNodeHandle Node = Builder.AddNodeByClassName(ClassName, Result, MajorVersion);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				Errors.Add(FString::Printf(TEXT("Could not add node %s."), *ClassLabel(Namespace, Name, Variant)));
			}
			return Node;
		}

		FMetasoundFrontendLiteral Parse(const FString& Value, FName DataType, const FString& What)
		{
			FMetasoundFrontendLiteral Literal;
			FString Error;
			if (!Metasound::Editor::TryParseLiteralValue(Value, DataType, Literal, Error))
			{
				Errors.Add(FString::Printf(TEXT("%s: cannot read \"%s\" as %s: %s"), *What, *Value, *DataType.ToString(), *Error));
			}
			return Literal;
		}

		/** Graph input with a default written as the Python script wrote it (parsed the same way). */
		FMetaSoundBuilderNodeOutputHandle AddInput(FName Name, FName DataType, const FString& Default)
		{
			const FMetasoundFrontendLiteral Literal = Parse(Default, DataType, FString::Printf(TEXT("Graph input %s"), *Name.ToString()));
			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			const FMetaSoundBuilderNodeOutputHandle Handle = Builder.AddGraphInputNode(Name, DataType, Literal, Result, /*bIsConstructorInput*/ false);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				Errors.Add(FString::Printf(TEXT("Could not add graph input %s (%s)."), *Name.ToString(), *DataType.ToString()));
			}
			return Handle;
		}

		FMetaSoundBuilderNodeInputHandle AddOutput(FName Name, FName DataType)
		{
			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			const FMetaSoundBuilderNodeInputHandle Handle = Builder.AddGraphOutputNode(Name, DataType, FMetasoundFrontendLiteral(), Result, /*bIsConstructorOutput*/ false);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				Errors.Add(FString::Printf(TEXT("Could not add graph output %s (%s)."), *Name.ToString(), *DataType.ToString()));
			}
			return Handle;
		}

		FMetaSoundBuilderNodeOutputHandle Out(const FMetaSoundNodeHandle& Node, FName Pin)
		{
			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			const FMetaSoundBuilderNodeOutputHandle Handle = Builder.FindNodeOutputByName(Node, Pin, Result);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				Errors.Add(FString::Printf(TEXT("Output pin \"%s\" not found."), *Pin.ToString()));
			}
			return Handle;
		}

		FMetaSoundBuilderNodeInputHandle In(const FMetaSoundNodeHandle& Node, FName Pin)
		{
			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			const FMetaSoundBuilderNodeInputHandle Handle = Builder.FindNodeInputByName(Node, Pin, Result);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				Errors.Add(FString::Printf(TEXT("Input pin \"%s\" not found."), *Pin.ToString()));
			}
			return Handle;
		}

		void Connect(const FMetaSoundBuilderNodeOutputHandle& From, const FMetaSoundBuilderNodeInputHandle& To)
		{
			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			Builder.ConnectNodes(From, To, Result);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				FName FromName, FromType, ToName, ToType;
				EMetaSoundBuilderResult Ignored;
				Builder.GetNodeOutputData(From, FromName, FromType, Ignored);
				Builder.GetNodeInputData(To, ToName, ToType, Ignored);
				Errors.Add(FString::Printf(TEXT("Could not connect %s (%s) -> %s (%s)."),
					*FromName.ToString(), *FromType.ToString(), *ToName.ToString(), *ToType.ToString()));
			}
		}

		void Connect(const FMetaSoundNodeHandle& FromNode, FName FromPin, const FMetaSoundNodeHandle& ToNode, FName ToPin)
		{
			Connect(Out(FromNode, FromPin), In(ToNode, ToPin));
		}

		/** Node pin default, parsed against the pin's own data type (as the toolset's SetDefaults does). */
		void SetDefault(const FMetaSoundNodeHandle& Node, FName Pin, const FString& Value)
		{
			const FMetaSoundBuilderNodeInputHandle Input = In(Node, Pin);
			FName PinName, DataType;
			EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
			Builder.GetNodeInputData(Input, PinName, DataType, Result);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				return; // In() already reported it.
			}
			const FMetasoundFrontendLiteral Literal = Parse(Value, DataType, FString::Printf(TEXT("Pin %s"), *Pin.ToString()));
			Builder.SetNodeInputDefault(Input, Literal, Result);
			if (Result != EMetaSoundBuilderResult::Succeeded)
			{
				Errors.Add(FString::Printf(TEXT("Could not set default of pin %s to %s."), *Pin.ToString(), *Value));
			}
		}
	};

	static FString JoinRepeated(const TCHAR* Value, int32 Count)
	{
		TArray<FString> Items;
		Items.Init(Value, Count);
		return FString::Printf(TEXT("[%s]"), *FString::Join(Items, TEXT(", ")));
	}

	static FString GetMetaSoundAssetName(const UAdaptiveMusicSongDefinition& Song)
	{
		FString SongName = Song.GetName();
		SongName.RemoveFromStart(TEXT("SONG_"), ESearchCase::CaseSensitive);
		return TEXT("MSS_") + SongName;
	}

	/** Package path of MSS_<Song>, next to the song. */
	static FString GetMetaSoundAssetPath(const UAdaptiveMusicSongDefinition& Song)
	{
		return FPackageName::GetLongPackagePath(Song.GetOutermost()->GetName()) / GetMetaSoundAssetName(Song);
	}

	/**
	 * Hash matches and the song's GeneratedMetaSound asset exists: nothing to do without bForce. Checks the song's own
	 * reference (as IsDataValid does), not MSS_<Song>, so a song pointing at another song's MetaSound is left alone.
	 */
	static bool IsUpToDate(const UAdaptiveMusicSongDefinition& Song)
	{
		UEditorAssetSubsystem* AssetSubsystem = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
		return AssetSubsystem
			&& !UAdaptiveMusicEditorLibrary::IsSongMetaSoundOutOfDate(&Song)
			&& AssetSubsystem->DoesAssetExist(Song.GeneratedMetaSound.ToSoftObjectPath().GetAssetPathString());
	}

	/** UAdaptiveMusicSettings::MusicSoundClass, loaded. Null if unset. */
	static USoundClass* LoadMusicSoundClass()
	{
		const TSoftObjectPtr<USoundClass>& SoftClass = UAdaptiveMusicSettings::Get()->MusicSoundClass;
		if (SoftClass.IsNull())
		{
			return nullptr;
		}
		USoundClass* SoundClass = SoftClass.LoadSynchronous();
		if (!SoundClass)
		{
			UE_LOG(LogAdaptiveMusicEditor, Warning, TEXT("MusicSoundClass %s could not be loaded."), *SoftClass.ToString());
		}
		return SoundClass;
	}
}

bool UAdaptiveMusicEditorLibrary::IsSongMetaSoundOutOfDate(const UAdaptiveMusicSongDefinition* Song)
{
	if (!Song)
	{
		return false;
	}
	// FString == is case-insensitive: hashes written by the Python generator (upper case) still match.
	return Song->GeneratedMetaSound.IsNull() || Song->GeneratedStemHash != Song->ComputeStemHash();
}

bool UAdaptiveMusicEditorLibrary::GenerateSongMetaSound(UAdaptiveMusicSongDefinition* Song, bool bForce, FString& OutMessage)
{
	using namespace AdaptiveMusicGenerator;

	OutMessage.Reset();
	if (!Song)
	{
		OutMessage = TEXT("No song given.");
		return false;
	}
	const FString SongLabel = Song->GetName();

	UEditorAssetSubsystem* AssetSubsystem = GEditor ? GEditor->GetEditorSubsystem<UEditorAssetSubsystem>() : nullptr;
	UMetaSoundEditorSubsystem* MetaSoundEditor = GEditor ? GEditor->GetEditorSubsystem<UMetaSoundEditorSubsystem>() : nullptr;
	UMetaSoundBuilderSubsystem* BuilderSubsystem = UMetaSoundBuilderSubsystem::Get();
	if (!AssetSubsystem || !MetaSoundEditor || !BuilderSubsystem)
	{
		OutMessage = FString::Printf(TEXT("%s: the editor / MetaSound subsystems are not available."), *SongLabel);
		return false;
	}

	// Up to date?
	const FString PackagePath = FPackageName::GetLongPackagePath(Song->GetOutermost()->GetName());
	const FString AssetName = GetMetaSoundAssetName(*Song);
	const FString AssetPath = GetMetaSoundAssetPath(*Song);
	if (!bForce && IsUpToDate(*Song))
	{
		OutMessage = FString::Printf(TEXT("%s: up to date (%s), skipped."), *SongLabel, *Song->GeneratedMetaSound.ToSoftObjectPath().GetAssetName());
		return true;
	}

	// Inputs.
	if (!Song->TempoMap)
	{
		OutMessage = FString::Printf(TEXT("%s has no TempoMap; Metronome-clock songs are not implemented in the generator yet."), *SongLabel);
		return false;
	}

	struct FStem
	{
		int32 LayerIndex = INDEX_NONE;
		FString WavePath;
	};
	TArray<FStem> Stems;
	int32 NumMissingWaves = 0;
	for (int32 LayerIndex = 0; LayerIndex < Song->Layers.Num(); ++LayerIndex)
	{
		for (const FAdaptiveMusicLayerVariant& Variant : Song->Layers[LayerIndex].Variants)
		{
			// A variant without a wave (a stem not recorded yet) still gets its slot, so stem indices stay
			// in step with the song; its wave player has no wave and stays silent.
			if (!Variant.Wave)
			{
				++NumMissingWaves;
				UE_LOG(LogTemp, Warning, TEXT("%s: layer %d (%s) has a variant with no wave; it will be silent."),
					*SongLabel, LayerIndex, *Song->Layers[LayerIndex].LayerTag.ToString());
			}
			Stems.Add({ LayerIndex, Variant.Wave ? Variant.Wave->GetPathName() : FString() });
		}
	}
	const int32 NumStems = Stems.Num();
	const int32 NumLayers = Song->Layers.Num();
	if (NumStems == 0)
	{
		OutMessage = FString::Printf(TEXT("%s: the song has no stems."), *SongLabel);
		return false;
	}

	// Builder.
	FMetaSoundBuilderNodeOutputHandle OnPlay;
	FMetaSoundBuilderNodeInputHandle OnFinished;
	TArray<FMetaSoundBuilderNodeInputHandle> AudioOuts;
	EMetaSoundBuilderResult CreateResult = EMetaSoundBuilderResult::Failed;
	const FName BuilderName(*(TEXT("AdaptiveMusicGen_") + AssetName));
	TStrongObjectPtr<UMetaSoundSourceBuilder> Builder(BuilderSubsystem->CreateSourceBuilder(
		BuilderName, OnPlay, OnFinished, AudioOuts, CreateResult, EMetaSoundOutputAudioFormat::Stereo, /*bIsOneShot*/ false));
	if (CreateResult != EMetaSoundBuilderResult::Succeeded || !Builder.IsValid() || AudioOuts.Num() < 2)
	{
		OutMessage = FString::Printf(TEXT("%s: could not create the MetaSound source builder."), *SongLabel);
		return false;
	}

	FGraph G(*Builder.Get());

	// Graph inputs / outputs (same order, names, types and defaults as the Python script).
	const FMetaSoundBuilderNodeOutputHandle InPlay = G.AddInput(TEXT("Play"), TEXT("Trigger"), FString());
	const FMetaSoundBuilderNodeOutputHandle InStop = G.AddInput(TEXT("Stop"), TEXT("Trigger"), FString());
	const FMetaSoundBuilderNodeOutputHandle InSeek = G.AddInput(TEXT("Seek"), TEXT("Trigger"), FString());
	const FMetaSoundBuilderNodeOutputHandle InSeekBar = G.AddInput(TEXT("SeekBar"), TEXT("Int32"), TEXT("1"));
	const FMetaSoundBuilderNodeOutputHandle InGains = G.AddInput(TEXT("Gains"), TEXT("Float:Array"), JoinRepeated(TEXT("1"), NumStems));
	const FMetaSoundBuilderNodeOutputHandle InCutoffs = G.AddInput(TEXT("Cutoffs"), TEXT("Float:Array"), JoinRepeated(TEXT("20000"), NumLayers));
	const FMetaSoundBuilderNodeOutputHandle InFadeTime = G.AddInput(TEXT("FadeTime"), TEXT("Time"), TEXT("0.5"));
	const FMetaSoundBuilderNodeOutputHandle InLoopEnabled = G.AddInput(TEXT("LoopEnabled"), TEXT("Bool"), TEXT("true"));
	const FMetaSoundBuilderNodeOutputHandle InRegionLoop = G.AddInput(TEXT("RegionLoop"), TEXT("Bool"), TEXT("false"));
	const FMetaSoundBuilderNodeOutputHandle InRegionStartBar = G.AddInput(TEXT("RegionStartBar"), TEXT("Int32"), TEXT("1"));
	const FMetaSoundBuilderNodeOutputHandle InRegionEndBar = G.AddInput(TEXT("RegionEndBar"), TEXT("Int32"), TEXT("5"));
	const FMetaSoundBuilderNodeInputHandle OutMidiClock = G.AddOutput(TEXT("MIDI Clock"), TEXT("MIDIClock"));

	// LoopTrig variable: Set + GetDelayed (the builder links the variable nodes itself).
	{
		EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
		Builder->AddGraphVariable(TEXT("LoopTrig"), TEXT("Trigger"), FMetasoundFrontendLiteral(), Result);
		if (Result != EMetaSoundBuilderResult::Succeeded)
		{
			G.Errors.Add(TEXT("Could not add graph variable LoopTrig."));
		}
	}
	EMetaSoundBuilderResult VarResult = EMetaSoundBuilderResult::Failed;
	const FMetaSoundNodeHandle VarSet = Builder->AddGraphVariableSetNode(TEXT("LoopTrig"), VarResult);
	if (VarResult != EMetaSoundBuilderResult::Succeeded)
	{
		G.Errors.Add(TEXT("Could not add the LoopTrig Set node."));
	}
	const FMetaSoundNodeHandle VarGetDelayed = Builder->AddGraphVariableGetDelayedNode(TEXT("LoopTrig"), VarResult);
	if (VarResult != EMetaSoundBuilderResult::Succeeded)
	{
		G.Errors.Add(TEXT("Could not add the LoopTrig GetDelayed node."));
	}

	// Fixed nodes.
	const FMetaSoundNodeHandle TriggerToTransport = G.AddNode(TEXT("HarmonixNodes"), TEXT("TriggerToTransport"));
	const FMetaSoundNodeHandle MidiPlayer = G.AddNode(TEXT("HarmonixNodes"), TEXT("MIDIPlayer"));
	const FMetaSoundNodeHandle WaveController = G.AddNode(TEXT("HarmonixNodes"), TEXT("TransportWavePlayerController"));
	const FMetaSoundNodeHandle BarBeatToSeek = G.AddNode(TEXT("HarmonixNodes"), TEXT("BarBeatToSeekTarget"));
	const FMetaSoundNodeHandle Repeat = G.AddNode(TEXT("UE"), TEXT("TriggerRepeat"));
	const FMetaSoundNodeHandle TimestampBuilder = G.AddNode(TEXT("HarmonixNodes"), TEXT("MusicTimestampBuilder"));
	const FMetaSoundNodeHandle TimestampTrigger = G.AddNode(TEXT("HarmonixNodes"), TEXT("MidiClockTimestampTrigger"));
	const FMetaSoundNodeHandle Route = G.AddNode(TEXT("TriggerRoute"), TEXT("Trigger Route (Int32, 2)"), TEXT("Int32"));

	// Per stem: WavePlayer, Get(gain), Get(cutoff), InterpTo, Biquad L/R, Multiply L/R.
	struct FStemNodes
	{
		FMetaSoundNodeHandle WavePlayer, GainGet, CutoffGet, Interp, BiquadL, BiquadR, MulL, MulR;
	};
	TArray<FStemNodes> StemNodes;
	StemNodes.SetNum(NumStems);
	for (FStemNodes& N : StemNodes)
	{
		N.WavePlayer = G.AddNode(TEXT("UE"), TEXT("Wave Player"), TEXT("Stereo"));
		N.GainGet = G.AddNode(TEXT("Array"), TEXT("Get"), TEXT("Float:Array"));
		N.CutoffGet = G.AddNode(TEXT("Array"), TEXT("Get"), TEXT("Float:Array"));
		N.Interp = G.AddNode(TEXT("UE"), TEXT("InterpTo"), TEXT("Audio"));
		N.BiquadL = G.AddNode(TEXT("UE"), TEXT("Biquad Filter"), TEXT("Audio"));
		N.BiquadR = G.AddNode(TEXT("UE"), TEXT("Biquad Filter"), TEXT("Audio"));
		N.MulL = G.AddNode(TEXT("UE"), TEXT("Multiply"), TEXT("Audio by Float"));
		N.MulR = G.AddNode(TEXT("UE"), TEXT("Multiply"), TEXT("Audio by Float"));
	}
	// Sum: 2 * (n - 1) Add nodes, the first n-1 for the left chain, the rest for the right.
	TArray<FMetaSoundNodeHandle> Adds;
	for (int32 i = 0; i < 2 * (NumStems - 1); ++i)
	{
		Adds.Add(G.AddNode(TEXT("UE"), TEXT("Add"), TEXT("Audio")));
	}

	if (!G.Errors.IsEmpty())
	{
		OutMessage = FString::Printf(TEXT("%s: %s"), *SongLabel, *FString::Join(G.Errors, TEXT(" ")));
		return false;
	}

	// Defaults.
	G.SetDefault(MidiPlayer, TEXT("MIDI File"), Song->TempoMap->GetPathName());
	G.SetDefault(Repeat, TEXT("Period"), TEXT("0.05"));

	// Transport / clock.
	G.Connect(InPlay, G.In(TriggerToTransport, TEXT("Play")));
	G.Connect(InStop, G.In(TriggerToTransport, TEXT("Stop")));
	G.Connect(TriggerToTransport, TEXT("Transport"), MidiPlayer, TEXT("Transport"));
	G.Connect(TriggerToTransport, TEXT("Transport"), WaveController, TEXT("Transport"));
	G.Connect(MidiPlayer, TEXT("MIDI Clock"), WaveController, TEXT("MIDI Clock"));
	G.Connect(InLoopEnabled, G.In(MidiPlayer, TEXT("Simple Loop")));
	G.Connect(G.Out(MidiPlayer, TEXT("MIDI Clock")), OutMidiClock);
	G.Connect(OnPlay, G.In(Repeat, TEXT("Start")));

	// Seek / region loop.
	G.Connect(InSeek, G.In(Route, TEXT("Set 0")));
	G.Connect(InSeekBar, G.In(Route, TEXT("Value 0")));
	G.Connect(VarGetDelayed, TEXT("Value"), Route, TEXT("Set 1"));
	G.Connect(InRegionStartBar, G.In(Route, TEXT("Value 1")));
	G.Connect(Route, TEXT("On Set"), TriggerToTransport, TEXT("Trigger Seek"));
	G.Connect(Route, TEXT("Value"), BarBeatToSeek, TEXT("Bar"));
	G.Connect(BarBeatToSeek, TEXT("Seek Target"), TriggerToTransport, TEXT("Seek Target"));
	G.Connect(InRegionEndBar, G.In(TimestampBuilder, TEXT("Bar")));
	G.Connect(TimestampBuilder, TEXT("Music Timestamp"), TimestampTrigger, TEXT("Music Timestamp"));
	G.Connect(MidiPlayer, TEXT("MIDI Clock"), TimestampTrigger, TEXT("MIDI Clock"));
	G.Connect(InRegionLoop, G.In(TimestampTrigger, TEXT("Enable")));
	G.Connect(TimestampTrigger, TEXT("Trigger Out"), VarSet, TEXT("Value"));

	// Stems.
	for (int32 i = 0; i < NumStems; ++i)
	{
		const FStemNodes& N = StemNodes[i];
		if (!Stems[i].WavePath.IsEmpty())
		{
			G.SetDefault(N.WavePlayer, TEXT("Wave Asset"), Stems[i].WavePath);
		}
		G.SetDefault(N.WavePlayer, TEXT("Loop"), TEXT("true"));
		G.SetDefault(N.GainGet, TEXT("Index"), FString::FromInt(i));
		G.SetDefault(N.CutoffGet, TEXT("Index"), FString::FromInt(Stems[i].LayerIndex));

		G.Connect(WaveController, TEXT("Play"), N.WavePlayer, TEXT("Play"));
		G.Connect(WaveController, TEXT("Stop"), N.WavePlayer, TEXT("Stop"));
		G.Connect(WaveController, TEXT("Start Time"), N.WavePlayer, TEXT("Start Time"));
		G.Connect(Repeat, TEXT("RepeatOut"), N.GainGet, TEXT("Trigger"));
		G.Connect(Repeat, TEXT("RepeatOut"), N.CutoffGet, TEXT("Trigger"));
		G.Connect(InGains, G.In(N.GainGet, TEXT("Array")));
		G.Connect(InCutoffs, G.In(N.CutoffGet, TEXT("Array")));
		G.Connect(InFadeTime, G.In(N.Interp, TEXT("Interp Time")));
		G.Connect(N.GainGet, TEXT("Element"), N.Interp, TEXT("Target"));
		G.Connect(N.WavePlayer, TEXT("Out Left"), N.BiquadL, TEXT("In"));
		G.Connect(N.WavePlayer, TEXT("Out Right"), N.BiquadR, TEXT("In"));
		G.Connect(N.CutoffGet, TEXT("Element"), N.BiquadL, TEXT("Cutoff Frequency"));
		G.Connect(N.CutoffGet, TEXT("Element"), N.BiquadR, TEXT("Cutoff Frequency"));
		G.Connect(N.BiquadL, TEXT("Out"), N.MulL, TEXT("PrimaryOperand"));
		G.Connect(N.BiquadR, TEXT("Out"), N.MulR, TEXT("PrimaryOperand"));
		G.Connect(N.Interp, TEXT("Value"), N.MulL, TEXT("AdditionalOperands"));
		G.Connect(N.Interp, TEXT("Value"), N.MulR, TEXT("AdditionalOperands"));
	}

	// Sum chains: left = Multiply L of every stem -> audio out 0, right = Multiply R -> audio out 1.
	auto Chain = [&](bool bLeft, const FMetaSoundBuilderNodeInputHandle& AudioOut)
	{
		auto Mul = [&](int32 StemIndex) -> const FMetaSoundNodeHandle& { return bLeft ? StemNodes[StemIndex].MulL : StemNodes[StemIndex].MulR; };
		if (NumStems == 1)
		{
			G.Connect(G.Out(Mul(0), TEXT("Out")), AudioOut);
			return;
		}
		const int32 Offset = bLeft ? 0 : NumStems - 1;
		auto Add = [&](int32 k) -> const FMetaSoundNodeHandle& { return Adds[Offset + k]; };
		G.Connect(Mul(0), TEXT("Out"), Add(0), TEXT("PrimaryOperand"));
		G.Connect(Mul(1), TEXT("Out"), Add(0), TEXT("AdditionalOperands"));
		for (int32 k = 1; k < NumStems - 1; ++k)
		{
			G.Connect(Add(k - 1), TEXT("Out"), Add(k), TEXT("PrimaryOperand"));
			G.Connect(Mul(k + 1), TEXT("Out"), Add(k), TEXT("AdditionalOperands"));
		}
		G.Connect(G.Out(Add(NumStems - 2), TEXT("Out")), AudioOut);
	};
	Chain(true, AudioOuts[0]);
	Chain(false, AudioOuts[1]);

	if (!G.Errors.IsEmpty())
	{
		OutMessage = FString::Printf(TEXT("%s: %s"), *SongLabel, *FString::Join(G.Errors, TEXT(" ")));
		return false;
	}

	// Layout (cosmetic): one column per stage, one row per stem.
	{
		EMetaSoundBuilderResult Ignored;
		auto Place = [&](const FMetaSoundNodeHandle& Node, double X, double Y) { MetaSoundEditor->SetNodeLocation(Builder.Get(), Node, FVector2D(X, Y), Ignored); };
		const TCHAR* InputNames[] = { TEXT("Play"), TEXT("Stop"), TEXT("Seek"), TEXT("SeekBar"), TEXT("LoopEnabled"), TEXT("RegionLoop"),
			TEXT("RegionStartBar"), TEXT("RegionEndBar"), TEXT("Gains"), TEXT("Cutoffs"), TEXT("FadeTime") };
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(InputNames)); ++i)
		{
			Place(Builder->FindGraphInputNode(InputNames[i], Ignored), -400.0, i * 80.0);
		}
		Place(Route, 0.0, 200.0);
		Place(BarBeatToSeek, 300.0, 300.0);
		Place(TimestampBuilder, 0.0, 500.0);
		Place(VarGetDelayed, -300.0, 900.0);
		Place(TriggerToTransport, 600.0, 0.0);
		Place(MidiPlayer, 900.0, 0.0);
		Place(TimestampTrigger, 1200.0, 400.0);
		Place(VarSet, 1500.0, 400.0);
		Place(Builder->FindGraphOutputNode(TEXT("MIDI Clock"), Ignored), 1500.0, 0.0);
		Place(WaveController, 1200.0, 150.0);
		Place(Repeat, 1200.0, 650.0);
		for (int32 i = 0; i < NumStems; ++i)
		{
			const FStemNodes& N = StemNodes[i];
			const double Y = 1000.0 + i * 450.0;
			Place(N.WavePlayer, 1600.0, Y);
			Place(N.GainGet, 1600.0, Y + 300.0);
			Place(N.CutoffGet, 1900.0, Y + 300.0);
			Place(N.BiquadL, 2000.0, Y);
			Place(N.BiquadR, 2000.0, Y + 150.0);
			Place(N.Interp, 2200.0, Y + 300.0);
			Place(N.MulL, 2400.0, Y);
			Place(N.MulR, 2400.0, Y + 150.0);
		}
		for (int32 k = 0; k < Adds.Num(); ++k)
		{
			const bool bLeft = k < NumStems - 1;
			const int32 Row = bLeft ? k : k - (NumStems - 1);
			Place(Adds[k], 2700.0 + Row * 250.0, bLeft ? 1000.0 : 1200.0);
		}
	}

	// Replace the old asset in place: move the loaded old MetaSound out of its package (to the transient package, where
	// it's garbage collected), then build the new one under the same name and save over the file. Nothing is deleted,
	// so a source control provider (Git, Perforce) is never asked to remove the file, which can fail half way and leave
	// the old object blocking the new asset's name.
	if (AssetSubsystem->DoesAssetExist(AssetPath))
	{
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *AssetPath, *AssetName);
		if (UObject* OldMetaSound = LoadObject<UObject>(nullptr, *ObjectPath))
		{
			const FName ReplacedName = MakeUniqueObjectName(GetTransientPackage(), OldMetaSound->GetClass(), FName(*(AssetName + TEXT("_Replaced"))));
			OldMetaSound->Rename(*ReplacedName.ToString(), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
			OldMetaSound->ClearFlags(RF_Public | RF_Standalone);
			OldMetaSound->MarkAsGarbage();
		}
	}

	EMetaSoundBuilderResult BuildResult = EMetaSoundBuilderResult::Failed;
	const TScriptInterface<IMetaSoundDocumentInterface> Built = MetaSoundEditor->BuildToAsset(Builder.Get(), Author, AssetName, PackagePath, BuildResult);
	UMetaSoundSource* MetaSound = Cast<UMetaSoundSource>(Built.GetObject());
	if (BuildResult != EMetaSoundBuilderResult::Succeeded || !MetaSound)
	{
		OutMessage = FString::Printf(TEXT("%s: building %s failed."), *SongLabel, *AssetPath);
		return false;
	}

	if (USoundClass* SoundClass = LoadMusicSoundClass())
	{
		MetaSound->Modify();
		MetaSound->SoundClassObject = SoundClass;
	}
	if (!AssetSubsystem->SaveLoadedAsset(MetaSound, /*bOnlyIfIsDirty*/ false))
	{
		OutMessage = FString::Printf(TEXT("%s: %s was built but could not be saved."), *SongLabel, *AssetPath);
		return false;
	}

	Song->Modify();
	Song->GeneratedMetaSound = MetaSound;
	Song->GeneratedStemHash = Song->ComputeStemHash();
	if (!AssetSubsystem->SaveLoadedAsset(Song, /*bOnlyIfIsDirty*/ false))
	{
		OutMessage = FString::Printf(TEXT("%s: %s built, but the song could not be saved."), *SongLabel, *AssetPath);
		return false;
	}

	OutMessage = FString::Printf(TEXT("%s: generated %s (%d stems, %d layers)."), *SongLabel, *MetaSound->GetPathName(), NumStems, NumLayers);
	if (NumMissingWaves > 0)
	{
		OutMessage += FString::Printf(TEXT(" %d stem(s) have no wave yet and are silent."), NumMissingWaves);
	}
	const int32 StemBudget = UAdaptiveMusicSettings::Get()->StemWarningThreshold;
	if (NumStems > StemBudget)
	{
		OutMessage += FString::Printf(TEXT(" Warning: more than %d stems may cost too much CPU."), StemBudget);
		UE_LOG(LogAdaptiveMusicEditor, Warning, TEXT("%s has %d stems (warning threshold %d)."), *SongLabel, NumStems, StemBudget);
	}
	return true;
}

int32 UAdaptiveMusicEditorLibrary::RegenerateAllSongsWithReport(bool bForce, TArray<FString>& OutReport, int32& OutNumFailed)
{
	OutReport.Reset();
	OutNumFailed = 0;

	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> SongAssets;
	AssetRegistry.GetAssetsByClass(UAdaptiveMusicSongDefinition::StaticClass()->GetClassPathName(), SongAssets, /*bSearchSubClasses*/ true);
	SongAssets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });

	int32 NumGenerated = 0;
	for (const FAssetData& AssetData : SongAssets)
	{
		UAdaptiveMusicSongDefinition* Song = Cast<UAdaptiveMusicSongDefinition>(AssetData.GetAsset());
		if (!Song)
		{
			OutReport.Add(FString::Printf(TEXT("%s: could not be loaded."), *AssetData.PackageName.ToString()));
			++OutNumFailed;
			continue;
		}

		const bool bWillSkip = !bForce && AdaptiveMusicGenerator::IsUpToDate(*Song);
		FString Message;
		if (GenerateSongMetaSound(Song, bForce, Message))
		{
			if (!bWillSkip)
			{
				++NumGenerated;
			}
		}
		else
		{
			++OutNumFailed;
		}
		OutReport.Add(Message);
	}

	for (const FString& Line : OutReport)
	{
		UE_LOG(LogAdaptiveMusicEditor, Log, TEXT("%s"), *Line);
	}
	return NumGenerated;
}

int32 UAdaptiveMusicEditorLibrary::RegenerateAllSongs(bool bForce)
{
	TArray<FString> Report;
	int32 NumFailed = 0;
	return RegenerateAllSongsWithReport(bForce, Report, NumFailed);
}
