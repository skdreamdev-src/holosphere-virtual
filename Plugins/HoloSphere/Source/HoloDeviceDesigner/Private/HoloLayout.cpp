#include "HoloLayout.h"

#include "Dom/JsonObject.h"
#include "HoloProjectSerializer.h"
#include "Misc/FileHelper.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include <cmath>

namespace HoloLayoutDetail
{
	static std::string S(const FString& F) { return HoloToStd(F); }

	static const FHoloComponentType* TypeOf(const FHoloComponentCatalog& Cat, const FHoloComponent& C) { return Cat.Find(C.TypeId); }

	static bool IsSource(const FHoloComponentCatalog& Cat, const FHoloComponent& C)
	{
		const FHoloComponentType* T = TypeOf(Cat, C);
		return T && T->IsSource();
	}

	static bool IsDetector(const FHoloComponentCatalog& Cat, const FHoloComponent& C)
	{
		const FHoloComponentType* T = TypeOf(Cat, C);
		return T && T->IsSensor();
	}

	static const FHoloPortDef* FirstPort(const FHoloComponentType* T, bool bOutput)
	{
		if (!T) { return nullptr; }
		return T->Ports.FindByPredicate([bOutput](const FHoloPortDef& P) { return P.bIsOutput == bOutput; });
	}

	static double Axial(const FHoloComponent& C, const holo::Vec3& Origin, const holo::Vec3& Axis)
	{
		return (C.Transform.GetPosition() - Origin).Dot(Axis);
	}

	static FString Name(const FHoloComponent& C) { return C.Label.IsEmpty() ? C.TypeId : C.Label; }
}

holo::ValidationReport FHoloLayoutValidator::Validate(const FHoloProject& P, const FHoloComponentCatalog& Cat, EHoloSolverDomain Domain)
{
	using namespace HoloLayoutDetail;
	holo::ValidationReport R = FHoloProjectSerializer::Validate(P, Cat);
	int32 Sources = 0, Detectors = 0;
	for (const FHoloComponent& C : P.Components)
	{
		if (!C.bEnabled) { continue; }
		Sources += IsSource(Cat, C) ? 1 : 0;
		Detectors += IsDetector(Cat, C) ? 1 : 0;
		const FHoloComponentType* T = TypeOf(Cat, C);
		if (!T) { continue; }
		const TCHAR* Needed = Domain == EHoloSolverDomain::Ray ? TEXT("ray") : Domain == EHoloSolverDomain::Wave ? TEXT("wave") : nullptr;
		if (Needed && !T->SupportsSolver(Needed))
		{
			R.Error("layout.unsupported_in_domain", holo::Format("'%s' (%s) is not supported by the %s solver. Disable it, or use the %s solver.",
				S(Name(C)).c_str(), S(T->Name).c_str(), TCHAR_TO_UTF8(Needed), Domain == EHoloSolverDomain::Ray ? "wave" : "ray"));
		}
	}
	if (Sources == 0)
	{
		R.Error("layout.no_source", "The layout has no enabled source. Add one from Component Library > Sources.");
	}
	if (Detectors == 0)
	{
		if (Domain == EHoloSolverDomain::Wave) { R.Error("layout.no_detector", "The wave solver needs an enabled sensor or observation plane at the end of the beam path."); }
		else { R.Warn("layout.no_detector", "No enabled sensor or observation plane: rays will be traced but nothing is measured."); }
	}
	for (int32 I = 0; I < P.Components.Num(); ++I)
	{
		for (int32 J = I + 1; J < P.Components.Num(); ++J)
		{
			const FHoloComponent& A = P.Components[I];
			const FHoloComponent& B = P.Components[J];
			if (A.bEnabled && B.bEnabled && FVector3d::Dist(A.Transform.PositionM, B.Transform.PositionM) < OverlapDistanceM)
			{
				R.Warn("layout.overlap", holo::Format("'%s' and '%s' are less than 1 mm apart.", S(Name(A)).c_str(), S(Name(B)).c_str()));
			}
		}
	}
	if (Domain == EHoloSolverDomain::Wave && Sources > 0)
	{
		FHoloOpticalChain Chain;
		BuildWaveChain(P, Cat, Chain, R);
	}
	if (Domain == EHoloSolverDomain::Ray && P.Connections.Num() > 0)
	{
		R.Info("layout.ray_connections", "The ray solver is non-sequential: rays interact with whatever they hit. Connections document the intended path only.");
	}
	return R;
}

bool FHoloLayoutValidator::BuildWaveChain(const FHoloProject& P, const FHoloComponentCatalog& Cat, FHoloOpticalChain& Out, holo::ValidationReport& R)
{
	using namespace HoloLayoutDetail;
	Out = FHoloOpticalChain();
	TArray<const FHoloComponent*> Sources;
	for (const FHoloComponent& C : P.Components)
	{
		if (C.bEnabled && IsSource(Cat, C)) { Sources.Add(&C); }
	}
	if (Sources.Num() != 1)
	{
		R.Error(Sources.Num() == 0 ? "layout.no_source" : "layout.multiple_sources",
			Sources.Num() == 0 ? "The wave solver needs exactly one enabled source." : "The scalar wave solver supports exactly one coherent source; disable the others.");
		return false;
	}
	const FHoloComponent& Src = *Sources[0];
	const holo::Vec3 Origin = Src.Transform.GetPosition();
	holo::Vec3 Axis;
	if (!Src.Transform.GetAxis().TryNormalized(Axis))
	{
		R.Error("layout.source_axis", "The source orientation is invalid.");
		return false;
	}
	Out.AxisDirection = Axis;
	TArray<const FHoloComponent*> Path;
	Path.Add(&Src);
	if (P.Connections.Num() > 0)
	{
		TSet<FGuid> Visited;
		Visited.Add(Src.Id);
		const FHoloComponent* Current = &Src;
		for (;;)
		{
			TArray<const FHoloComponent*> Next;
			for (const FHoloConnection* C : P.ConnectionsFrom(Current->Id))
			{
				const FHoloComponent* T = P.FindComponent(C->ToComponent);
				if (T && T->bEnabled) { Next.Add(T); }
			}
			if (Next.Num() == 0) { break; }
			if (Next.Num() > 1)
			{
				R.Error("layout.branching", holo::Format("'%s' feeds %d components. The wave solver follows a single path; use the ray solver for branching layouts.", S(Name(*Current)).c_str(), Next.Num()));
				return false;
			}
			if (Visited.Contains(Next[0]->Id))
			{
				R.Error("layout.cycle", "The connections form a loop.");
				return false;
			}
			Visited.Add(Next[0]->Id);
			Current = Next[0];
			Path.Add(Current);
		}
		for (const FHoloComponent& C : P.Components)
		{
			if (C.bEnabled && !Visited.Contains(C.Id))
			{
				R.Warn("layout.unconnected", holo::Format("'%s' is enabled but not on the connected beam path; the wave solver ignores it.", S(Name(C)).c_str()));
			}
		}
	}
	else
	{
		Out.bInferredFromGeometry = true;
		TArray<const FHoloComponent*> Rest;
		for (const FHoloComponent& C : P.Components)
		{
			const FHoloComponentType* T = TypeOf(Cat, C);
			if (C.bEnabled && &C != &Src && T && T->SupportsSolver(TEXT("wave"))) { Rest.Add(&C); }
		}
		Rest.Sort([&Origin, &Axis](const FHoloComponent& A, const FHoloComponent& B) { return Axial(A, Origin, Axis) < Axial(B, Origin, Axis); });
		Path.Append(Rest);
		R.Info("layout.chain_inferred", "No connections: the beam path is taken in order of position along the source axis.");
	}

	double PrevAxial = 0.0;
	bool bOk = true;
	for (int32 I = 0; I < Path.Num(); ++I)
	{
		const FHoloComponent& C = *Path[I];
		const double T = Axial(C, Origin, Axis);
		FHoloChainElement E;
		E.ComponentId = C.Id;
		E.TypeId = C.TypeId;
		E.AxialPositionM = T;
		E.DistanceFromPreviousM = I == 0 ? 0.0 : T - PrevAxial;
		if (I > 0)
		{
			const holo::Vec3 Lateral = C.Transform.GetPosition() - Origin - Axis * T;
			if (Lateral.Length() > CoaxialToleranceM)
			{
				R.Error("layout.not_coaxial", holo::Format("'%s' is %.3g mm off the source axis. Use 'Align to axis' (the scalar wave solver models coaxial systems only).", S(Name(C)).c_str(), Lateral.Length() * 1e3));
				bOk = false;
			}
			if (E.DistanceFromPreviousM < 0.0)
			{
				R.Error("layout.backwards", holo::Format("'%s' is %.3g mm behind the previous element. Positions must increase along the beam.", S(Name(C)).c_str(), -E.DistanceFromPreviousM * 1e3));
				bOk = false;
			}
			holo::Vec3 CAxis;
			if (C.Transform.GetAxis().TryNormalized(CAxis) && std::fabs(CAxis.Dot(Axis)) < std::cos(TiltToleranceRad))
			{
				R.Warn("layout.tilted", holo::Format("'%s' is tilted relative to the beam; the scalar wave solver treats it as perpendicular to the beam.", S(Name(C)).c_str()));
			}
			const bool bDetector = IsDetector(Cat, C);
			if (bDetector && I != Path.Num() - 1)
			{
				R.Error("layout.detector_mid_path", holo::Format("'%s' is a detector but is not the last element of the beam path.", S(Name(C)).c_str()));
				bOk = false;
			}
		}
		PrevAxial = T;
		Out.Elements.Add(E);
	}
	if (Path.Num() < 2 || !IsDetector(Cat, *Path.Last()))
	{
		R.Error("layout.chain_no_detector", "The beam path must end at a sensor or observation plane.");
		bOk = false;
	}
	return bOk;
}

FVector3d FHoloLayoutOps::Snap(const FVector3d& P, double GridM)
{
	if (!(GridM > 0.0) || !std::isfinite(GridM)) { return P; }
	return FVector3d(std::round(P.X / GridM) * GridM, std::round(P.Y / GridM) * GridM, std::round(P.Z / GridM) * GridM);
}

FGuid FHoloLayoutOps::AddComponent(FHoloProject& Project, const FHoloComponentCatalog& Catalog, const FString& TypeId, const FVector3d& PositionM, const FString& Label)
{
	FHoloComponent C;
	if (!Catalog.MakeDefaultComponent(TypeId, C)) { return FGuid(); }
	C.Transform.PositionM = PositionM;
	if (!Label.IsEmpty()) { C.Label = Label; }
	Project.Components.Add(C);
	return C.Id;
}

FGuid FHoloLayoutOps::Duplicate(FHoloProject& Project, const FGuid& Id, const FVector3d& OffsetM)
{
	const FHoloComponent* Src = Project.FindComponent(Id);
	if (!Src) { return FGuid(); }
	FHoloComponent Copy = *Src;
	Copy.Id = FGuid::NewGuid();
	Copy.Label = Src->Label + TEXT(" (copy)");
	Copy.Transform.PositionM += OffsetM;
	Project.Components.Add(Copy);
	return Copy.Id;
}

int32 FHoloLayoutOps::AlignToAxisOf(FHoloProject& Project, const TArray<FGuid>& Ids, const FGuid& Reference)
{
	const FHoloComponent* Ref = Project.FindComponent(Reference);
	if (!Ref) { return 0; }
	const holo::Vec3 Origin = Ref->Transform.GetPosition();
	holo::Vec3 Axis;
	if (!Ref->Transform.GetAxis().TryNormalized(Axis)) { return 0; }
	const FVector3d RefRot = Ref->Transform.RotationDeg;
	int32 N = 0;
	for (const FGuid& Id : Ids)
	{
		FHoloComponent* C = Project.FindComponent(Id);
		if (!C || Id == Reference) { continue; }
		const double T = (C->Transform.GetPosition() - Origin).Dot(Axis);
		const holo::Vec3 OnAxis = Origin + Axis * T;
		C->Transform.PositionM = FVector3d(OnAxis.X, OnAxis.Y, OnAxis.Z);
		C->Transform.RotationDeg = RefRot;
		++N;
	}
	return N;
}

int32 FHoloLayoutOps::DistributeAlongAxis(FHoloProject& Project, const TArray<FGuid>& Ids)
{
	TArray<FHoloComponent*> Items;
	for (const FGuid& Id : Ids)
	{
		if (FHoloComponent* C = Project.FindComponent(Id)) { Items.Add(C); }
	}
	if (Items.Num() < 3) { return 0; }
	holo::Vec3 Axis;
	if (!Items[0]->Transform.GetAxis().TryNormalized(Axis)) { return 0; }
	const holo::Vec3 Origin = Items[0]->Transform.GetPosition();
	Items.Sort([&](const FHoloComponent& A, const FHoloComponent& B) { return (A.Transform.GetPosition() - Origin).Dot(Axis) < (B.Transform.GetPosition() - Origin).Dot(Axis); });
	const double T0 = (Items[0]->Transform.GetPosition() - Origin).Dot(Axis);
	const double T1 = (Items.Last()->Transform.GetPosition() - Origin).Dot(Axis);
	for (int32 I = 1; I < Items.Num() - 1; ++I)
	{
		const double Target = T0 + (T1 - T0) * I / (Items.Num() - 1);
		const holo::Vec3 P = Items[I]->Transform.GetPosition();
		const double Current = (P - Origin).Dot(Axis);
		const holo::Vec3 NewP = P + Axis * (Target - Current);
		Items[I]->Transform.PositionM = FVector3d(NewP.X, NewP.Y, NewP.Z);
	}
	return Items.Num() - 2;
}

int32 FHoloLayoutOps::SetGroup(FHoloProject& Project, const TArray<FGuid>& Ids, const FString& GroupName)
{
	int32 N = 0;
	for (const FGuid& Id : Ids)
	{
		if (FHoloComponent* C = Project.FindComponent(Id))
		{
			if (GroupName.IsEmpty()) { C->Metadata.Remove(TEXT("group")); }
			else { C->Metadata.Add(TEXT("group"), GroupName); }
			++N;
		}
	}
	return N;
}

bool FHoloLayoutOps::Connect(FHoloProject& P, const FHoloComponentCatalog& Cat, const FGuid& From, const FString& FromPort, const FGuid& To, const FString& ToPort, holo::ValidationReport& R)
{
	using namespace HoloLayoutDetail;
	const FHoloComponent* A = P.FindComponent(From);
	const FHoloComponent* B = P.FindComponent(To);
	if (!A || !B) { R.Error("connection.dangling", "Both components must exist."); return false; }
	if (From == To) { R.Error("connection.self", "A component cannot be connected to itself."); return false; }
	const FHoloPortDef* FP = TypeOf(Cat, *A) ? TypeOf(Cat, *A)->FindPort(FromPort) : nullptr;
	const FHoloPortDef* TP = TypeOf(Cat, *B) ? TypeOf(Cat, *B)->FindPort(ToPort) : nullptr;
	if (!FP || !FP->bIsOutput) { R.Error("connection.from_port", holo::Format("'%s' has no output port '%s'.", S(Name(*A)).c_str(), S(FromPort).c_str())); return false; }
	if (!TP || TP->bIsOutput) { R.Error("connection.to_port", holo::Format("'%s' has no input port '%s'.", S(Name(*B)).c_str(), S(ToPort).c_str())); return false; }
	for (const FHoloConnection& C : P.Connections)
	{
		if (C.ToComponent == To && C.ToPort == ToPort)
		{
			R.Error("connection.input_taken", holo::Format("Input '%s' of '%s' is already connected. Disconnect it first.", S(ToPort).c_str(), S(Name(*B)).c_str()));
			return false;
		}
		if (C.FromComponent == From && C.FromPort == FromPort)
		{
			R.Error("connection.output_taken", holo::Format("Output '%s' of '%s' is already connected. Disconnect it first.", S(FromPort).c_str(), S(Name(*A)).c_str()));
			return false;
		}
	}
	P.Connections.Add({ From, FromPort, To, ToPort });
	return true;
}

int32 FHoloLayoutOps::DisconnectAll(FHoloProject& Project, const FGuid& Id)
{
	return Project.Connections.RemoveAll([&Id](const FHoloConnection& C) { return C.FromComponent == Id || C.ToComponent == Id; });
}

bool FHoloLayoutOps::AutoConnectChain(FHoloProject& P, const FHoloComponentCatalog& Cat, holo::ValidationReport& R)
{
	using namespace HoloLayoutDetail;
	const FHoloComponent* Src = P.Components.FindByPredicate([&Cat](const FHoloComponent& C) { return C.bEnabled && IsSource(Cat, C); });
	if (!Src) { R.Error("layout.no_source", "Auto-connect needs an enabled source."); return false; }
	const holo::Vec3 Origin = Src->Transform.GetPosition();
	holo::Vec3 Axis;
	if (!Src->Transform.GetAxis().TryNormalized(Axis)) { R.Error("layout.source_axis", "The source orientation is invalid."); return false; }
	TArray<const FHoloComponent*> Order;
	for (const FHoloComponent& C : P.Components)
	{
		if (C.bEnabled && &C != Src && !IsSource(Cat, C) && Axial(C, Origin, Axis) >= 0.0) { Order.Add(&C); }
	}
	Order.Sort([&](const FHoloComponent& A, const FHoloComponent& B) { return Axial(A, Origin, Axis) < Axial(B, Origin, Axis); });
	TArray<FHoloConnection> NewConnections;
	const FHoloComponent* Prev = Src;
	for (const FHoloComponent* Next : Order)
	{
		const FHoloPortDef* Out = FirstPort(TypeOf(Cat, *Prev), true);
		const FHoloPortDef* In = FirstPort(TypeOf(Cat, *Next), false);
		if (!Out) { break; }
		if (!In) { continue; }
		NewConnections.Add({ Prev->Id, Out->Name, Next->Id, In->Name });
		Prev = Next;
	}
	P.Connections = MoveTemp(NewConnections);
	R.Info("layout.auto_connected", holo::Format("Connected %d components in axial order.", P.Connections.Num()));
	return true;
}

FString FHoloPresetLibrary::ToJson(const FHoloProject& Project, const TArray<FGuid>& Ids, const FString& PresetName)
{
	TArray<const FHoloComponent*> Items;
	for (const FGuid& Id : Ids)
	{
		if (const FHoloComponent* C = Project.FindComponent(Id)) { Items.Add(C); }
	}
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("preset_schema"), TEXT("1.0.0"));
	Root->SetStringField(TEXT("name"), PresetName);
	const FVector3d Origin = Items.Num() > 0 ? Items[0]->Transform.PositionM : FVector3d::ZeroVector;
	FHoloProject Sub;
	for (const FHoloComponent* C : Items)
	{
		FHoloComponent Copy = *C;
		Copy.Transform.PositionM -= Origin;
		Sub.Components.Add(Copy);
	}
	for (const FHoloConnection& C : Project.Connections)
	{
		if (Ids.Contains(C.FromComponent) && Ids.Contains(C.ToComponent)) { Sub.Connections.Add(C); }
	}
	const TSharedRef<FJsonObject> Design = FHoloProjectSerializer::DesignToJson(Sub);
	Root->SetField(TEXT("components"), Design->TryGetField(TEXT("components")));
	Root->SetField(TEXT("connections"), Design->TryGetField(TEXT("connections")));
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Root, W);
	return Out;
}

bool FHoloPresetLibrary::InsertFromJson(const FString& Json, FHoloProject& Project, const FHoloComponentCatalog& Catalog, const FVector3d& OriginM, TArray<FGuid>& OutNewIds, holo::ValidationReport& R)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	FString Schema;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetStringField(TEXT("preset_schema"), Schema) || !Schema.StartsWith(TEXT("1.")))
	{
		R.Error("preset.parse", "The preset file is not a valid HOLOSPHERE preset (preset_schema 1.x).");
		return false;
	}
	// Reuse the project loader for full validation: wrap the preset as a minimal project.
	TSharedRef<FJsonObject> Wrapper = MakeShared<FJsonObject>();
	Wrapper->SetStringField(TEXT("schema_version"), TEXT("1.1.0"));
	Wrapper->SetStringField(TEXT("project_id"), FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphensLower));
	Wrapper->SetStringField(TEXT("name"), TEXT("preset"));
	Wrapper->SetStringField(TEXT("units"), TEXT("SI"));
	Wrapper->SetField(TEXT("components"), Root->TryGetField(TEXT("components")));
	Wrapper->SetField(TEXT("connections"), Root->TryGetField(TEXT("connections")));
	FString WrapperJson;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&WrapperJson);
	FJsonSerializer::Serialize(Wrapper, W);
	FHoloProject Sub;
	const FHoloLoadResult LR = FHoloProjectSerializer::FromJsonString(WrapperJson, Sub, Catalog);
	R.Append(LR.Report);
	if (!LR.bSuccess) { return false; }
	TMap<FGuid, FGuid> Remap;
	for (FHoloComponent C : Sub.Components)
	{
		const FGuid NewId = FGuid::NewGuid();
		Remap.Add(C.Id, NewId);
		C.Id = NewId;
		C.Transform.PositionM += OriginM;
		Project.Components.Add(C);
		OutNewIds.Add(NewId);
	}
	for (const FHoloConnection& C : Sub.Connections)
	{
		Project.Connections.Add({ Remap[C.FromComponent], C.FromPort, Remap[C.ToComponent], C.ToPort });
	}
	return true;
}

bool FHoloPresetLibrary::SaveToFile(const FString& Path, const FString& Json, holo::ValidationReport& R)
{
	if (!Path.EndsWith(TEXT(".holopreset.json"), ESearchCase::IgnoreCase))
	{
		R.Error("preset.extension", "Preset files must use the .holopreset.json extension.");
		return false;
	}
	if (!FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		R.Error("preset.write", holo::Format("Could not write '%s'.", TCHAR_TO_UTF8(*Path)));
		return false;
	}
	return true;
}

bool FHoloPresetLibrary::LoadFromFile(const FString& Path, FString& OutJson, holo::ValidationReport& R)
{
	if (!Path.EndsWith(TEXT(".holopreset.json"), ESearchCase::IgnoreCase) || !FFileHelper::LoadFileToString(OutJson, *Path))
	{
		R.Error("preset.read", holo::Format("Could not read preset '%s'.", TCHAR_TO_UTF8(*Path)));
		return false;
	}
	return true;
}
