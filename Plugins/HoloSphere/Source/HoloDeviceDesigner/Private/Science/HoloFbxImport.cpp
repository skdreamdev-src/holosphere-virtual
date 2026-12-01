// Binary FBX geometry reader. The FBX binary layout (node records, typed properties, zlib-compressed arrays) is
// publicly documented by the Blender Foundation (io_scene_fbx, "FBX binary file format specification") and
// code.blender.org. Only FBX 7.1+ (FBX 2011 and newer) object/connection files are read.
#include "Science/HoloMeshImport.h"

#include "HoloMeshMath.h"
#include "Science/HoloInflate.h"

#include <cmath>
#include <cstring>
#include <map>
#include <tuple>
#include <unordered_map>

namespace holo::mesh
{
	namespace fbx_detail
	{
		using detail::Mat4;

		constexpr char kMagic[] = "Kaydara FBX Binary  ";
		constexpr int kMaxDepth = 64;
		constexpr size_t kMaxNodes = 2000000;
		constexpr size_t kMaxProps = 4000000;
		constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

		struct Prop
		{
			char Type = 0;
			int64_t I = 0;
			double D = 0.0;
			std::string S;
			std::vector<double> ArrD;   // f, d
			std::vector<int64_t> ArrI;  // i, l, b

			bool IsNumeric() const { return Type == 'Y' || Type == 'C' || Type == 'I' || Type == 'L' || Type == 'F' || Type == 'D'; }
			double AsDouble() const { return (Type == 'F' || Type == 'D') ? D : static_cast<double>(I); }
			int64_t AsInt() const { return (Type == 'F' || Type == 'D') ? static_cast<int64_t>(D) : I; }
		};

		struct Node
		{
			std::string Name;
			std::vector<Prop> Props;
			std::vector<Node> Children;

			const Node* Child(const char* N) const
			{
				for (const Node& C : Children) { if (C.Name == N) { return &C; } }
				return nullptr;
			}
		};

		struct Reader
		{
			const uint8_t* Data = nullptr;
			size_t Size = 0;
			uint32_t Version = 0;
			size_t NodeCount = 0;
			size_t PropCount = 0;
			size_t DecodedBytes = 0;
			size_t MaxDecodedBytes = 0;
			std::string Error;

			bool Fail(const std::string& E) { if (Error.empty()) { Error = E; } return false; }

			template <typename T>
			bool Read(size_t& Pos, T& Out)
			{
				if (Pos + sizeof(T) > Size) { return Fail("The FBX file is truncated."); }
				std::memcpy(&Out, Data + Pos, sizeof(T));
				Pos += sizeof(T);
				return true;
			}

			bool ReadArray(size_t& Pos, char Type, Prop& P)
			{
				uint32_t Count = 0, Encoding = 0, Bytes = 0;
				if (!Read(Pos, Count) || !Read(Pos, Encoding) || !Read(Pos, Bytes)) { return false; }
				if (Pos + Bytes > Size) { return Fail("An FBX array is truncated."); }
				const size_t Elem = (Type == 'd' || Type == 'l') ? 8 : (Type == 'b') ? 1 : 4;
				const uint64_t Raw = static_cast<uint64_t>(Count) * Elem;
				if (Raw > MaxDecodedBytes - DecodedBytes) { return Fail("The FBX file's arrays are larger than the import limit."); }
				std::vector<uint8_t> Buffer;
				const uint8_t* Src = Data + Pos;
				if (Encoding == 1)
				{
					std::string Err;
					Buffer.reserve(static_cast<size_t>(Raw));
					if (!compress::InflateZlib(Src, Bytes, Buffer, static_cast<size_t>(Raw), Err) || Buffer.size() != Raw) { return Fail("An FBX array could not be decompressed. " + Err); }
					Src = Buffer.data();
				}
				else if (Encoding != 0 || Bytes != Raw)
				{
					return Fail("An FBX array has an unknown encoding.");
				}
				DecodedBytes += static_cast<size_t>(Raw);
				P.Type = Type;
				if (Type == 'f' || Type == 'd')
				{
					P.ArrD.resize(Count);
					for (uint32_t K = 0; K < Count; ++K)
					{
						if (Type == 'f') { float V; std::memcpy(&V, Src + K * 4, 4); P.ArrD[K] = V; }
						else { double V; std::memcpy(&V, Src + K * 8, 8); P.ArrD[K] = V; }
					}
				}
				else
				{
					P.ArrI.resize(Count);
					for (uint32_t K = 0; K < Count; ++K)
					{
						if (Type == 'i') { int32_t V; std::memcpy(&V, Src + K * 4, 4); P.ArrI[K] = V; }
						else if (Type == 'l') { int64_t V; std::memcpy(&V, Src + K * 8, 8); P.ArrI[K] = V; }
						else { P.ArrI[K] = Src[K] ? 1 : 0; }
					}
				}
				Pos += Bytes;
				return true;
			}

			bool ReadProp(size_t& Pos, Prop& P)
			{
				char Type = 0;
				if (!Read(Pos, Type)) { return false; }
				P.Type = Type;
				switch (Type)
				{
				case 'Y': { int16_t V; if (!Read(Pos, V)) { return false; } P.I = V; return true; }
				case 'C': { uint8_t V; if (!Read(Pos, V)) { return false; } P.I = V ? 1 : 0; return true; }
				case 'I': { int32_t V; if (!Read(Pos, V)) { return false; } P.I = V; return true; }
				case 'L': { int64_t V; if (!Read(Pos, V)) { return false; } P.I = V; return true; }
				case 'F': { float V; if (!Read(Pos, V)) { return false; } P.D = V; return true; }
				case 'D': { double V; if (!Read(Pos, V)) { return false; } P.D = V; return true; }
				case 'S':
				case 'R':
				{
					uint32_t Len = 0;
					if (!Read(Pos, Len)) { return false; }
					if (Pos + Len > Size) { return Fail("An FBX string is truncated."); }
					P.S.assign(reinterpret_cast<const char*>(Data + Pos), Len);
					Pos += Len;
					return true;
				}
				case 'f': case 'd': case 'l': case 'i': case 'b':
					return ReadArray(Pos, Type, P);
				default:
					return Fail("The FBX file contains an unknown property type.");
				}
			}

			/** Reads one node record at Pos. bNull is set for the empty record that ends a node list. */
			bool ReadNode(size_t& Pos, Node& N, bool& bNull, int Depth)
			{
				if (Depth > kMaxDepth) { return Fail("The FBX node hierarchy is too deep."); }
				if (++NodeCount > kMaxNodes) { return Fail("The FBX file has too many records."); }
				uint64_t EndOffset = 0, NumProps = 0, PropBytes = 0;
				if (Version >= 7500)
				{
					if (!Read(Pos, EndOffset) || !Read(Pos, NumProps) || !Read(Pos, PropBytes)) { return false; }
				}
				else
				{
					uint32_t E = 0, Np = 0, Pb = 0;
					if (!Read(Pos, E) || !Read(Pos, Np) || !Read(Pos, Pb)) { return false; }
					EndOffset = E; NumProps = Np; PropBytes = Pb;
				}
				uint8_t NameLen = 0;
				if (!Read(Pos, NameLen)) { return false; }
				bNull = EndOffset == 0;
				if (bNull) { return true; }
				if (EndOffset > Size || EndOffset <= Pos || Pos + NameLen > Size) { return Fail("The FBX file is corrupt (bad record offset)."); }
				N.Name.assign(reinterpret_cast<const char*>(Data + Pos), NameLen);
				Pos += NameLen;
				const size_t PropEnd = Pos + static_cast<size_t>(PropBytes);
				if (PropBytes > Size || PropEnd > EndOffset || NumProps > PropBytes) { return Fail("The FBX file is corrupt (bad property list)."); }
				for (uint64_t K = 0; K < NumProps; ++K)
				{
					if (++PropCount > kMaxProps) { return Fail("The FBX file has too many properties."); }
					N.Props.emplace_back();
					if (!ReadProp(Pos, N.Props.back())) { return false; }
				}
				if (Pos != PropEnd) { return Fail("The FBX file is corrupt (property list length)."); }
				while (Pos < EndOffset)
				{
					Node C;
					bool bChildNull = false;
					if (!ReadNode(Pos, C, bChildNull, Depth + 1)) { return false; }
					if (bChildNull) { break; }
					N.Children.push_back(std::move(C));
				}
				Pos = static_cast<size_t>(EndOffset);
				return true;
			}
		};

		/** Properties70 lookup: P: "Name", "type", "label", "flags", values... */
		const Node* FindP(const Node* Owner, const char* Name)
		{
			const Node* Props = Owner ? Owner->Child("Properties70") : nullptr;
			if (!Props) { return nullptr; }
			for (const Node& P : Props->Children)
			{
				if (P.Name == "P" && !P.Props.empty() && P.Props[0].S == Name) { return &P; }
			}
			return nullptr;
		}

		double GetP(const Node* Owner, const char* Name, double Default)
		{
			const Node* P = FindP(Owner, Name);
			return (P && P->Props.size() >= 5 && P->Props[4].IsNumeric()) ? P->Props[4].AsDouble() : Default;
		}

		Vec3 GetP3(const Node* Owner, const char* Name, const Vec3& Default)
		{
			const Node* P = FindP(Owner, Name);
			if (!P || P->Props.size() < 7 || !P->Props[4].IsNumeric() || !P->Props[5].IsNumeric() || !P->Props[6].IsNumeric()) { return Default; }
			return Vec3(P->Props[4].AsDouble(), P->Props[5].AsDouble(), P->Props[6].AsDouble());
		}

		/** Euler angles in degrees, FBX rotation order enum (0 XYZ .. 5 ZYX): for order "ABC" the matrix is R_C * R_B * R_A. */
		Mat4 EulerMatrix(const Vec3& Deg, int Order)
		{
			static const int Orders[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 2, 0 }, { 1, 0, 2 }, { 2, 0, 1 }, { 2, 1, 0 } };
			const int* O = Orders[(Order >= 0 && Order < 6) ? Order : 0];
			const double A[3] = { Deg.X * kDegToRad, Deg.Y * kDegToRad, Deg.Z * kDegToRad };
			return Mat4::AxisRotation(O[2], A[O[2]]) * Mat4::AxisRotation(O[1], A[O[1]]) * Mat4::AxisRotation(O[0], A[O[0]]);
		}

		/** Local transform of a Model, following the FBX SDK formula (pivots, offsets, pre/post rotation). */
		Mat4 ModelLocal(const Node& Model)
		{
			const Vec3 Zero, One(1, 1, 1);
			const bool bRotActive = GetP(&Model, "RotationActive", 0.0) != 0.0;
			const int Order = bRotActive ? static_cast<int>(GetP(&Model, "RotationOrder", 0.0)) : 0;
			const Mat4 T = Mat4::Translation(GetP3(&Model, "Lcl Translation", Zero));
			const Mat4 R = EulerMatrix(GetP3(&Model, "Lcl Rotation", Zero), Order);
			const Mat4 S = Mat4::Scale(GetP3(&Model, "Lcl Scaling", One));
			const Mat4 Roff = Mat4::Translation(GetP3(&Model, "RotationOffset", Zero));
			const Vec3 RpV = GetP3(&Model, "RotationPivot", Zero);
			const Mat4 Rp = Mat4::Translation(RpV), RpInv = Mat4::Translation(-RpV);
			const Mat4 Soff = Mat4::Translation(GetP3(&Model, "ScalingOffset", Zero));
			const Vec3 SpV = GetP3(&Model, "ScalingPivot", Zero);
			const Mat4 Sp = Mat4::Translation(SpV), SpInv = Mat4::Translation(-SpV);
			Mat4 Pre, PostInv;
			if (bRotActive)
			{
				Pre = EulerMatrix(GetP3(&Model, "PreRotation", Zero), 0);
				Mat4 Post = EulerMatrix(GetP3(&Model, "PostRotation", Zero), 0);
				Post.InverseAffine(PostInv);
			}
			return T * Roff * Rp * Pre * R * PostInv * RpInv * Soff * Sp * S * SpInv;
		}

		/** Geometric transform of a Model: applies to its geometry only and is not inherited. */
		Mat4 ModelGeometric(const Node& Model)
		{
			const Vec3 Zero, One(1, 1, 1);
			return Mat4::Translation(GetP3(&Model, "GeometricTranslation", Zero)) * EulerMatrix(GetP3(&Model, "GeometricRotation", Zero), 0) *
				Mat4::Scale(GetP3(&Model, "GeometricScaling", One));
		}

		struct LayerRef
		{
			const std::vector<double>* Values = nullptr;
			const std::vector<int64_t>* Index = nullptr;
			int Stride = 3;
			enum class EMap { None, PolygonVertex, ControlPoint, Polygon, AllSame } Map = EMap::None;

			/** Direct value index for a corner, or -1. */
			int64_t Resolve(int64_t CornerIndex, int64_t ControlPoint, int64_t PolygonIndex) const
			{
				if (!Values || Map == EMap::None) { return -1; }
				int64_t I = Map == EMap::PolygonVertex ? CornerIndex : Map == EMap::ControlPoint ? ControlPoint : Map == EMap::Polygon ? PolygonIndex : 0;
				if (Index)
				{
					if (I < 0 || static_cast<size_t>(I) >= Index->size()) { return -1; }
					I = (*Index)[static_cast<size_t>(I)];
				}
				if (I < 0 || static_cast<size_t>(I + 1) * static_cast<size_t>(Stride) > Values->size()) { return -1; }
				return I;
			}
		};

		LayerRef Layer(const Node* Geometry, const char* LayerName, const char* ValuesName, const char* IndexName, int Stride)
		{
			LayerRef L;
			L.Stride = Stride;
			const Node* E = Geometry->Child(LayerName);
			if (!E) { return L; }
			const Node* V = E->Child(ValuesName);
			if (!V || V->Props.empty() || V->Props[0].ArrD.empty()) { return L; }
			L.Values = &V->Props[0].ArrD;
			const Node* MapN = E->Child("MappingInformationType");
			const Node* RefN = E->Child("ReferenceInformationType");
			const std::string Map = MapN && !MapN->Props.empty() ? MapN->Props[0].S : std::string();
			const std::string Ref = RefN && !RefN->Props.empty() ? RefN->Props[0].S : std::string("Direct");
			if (Map == "ByPolygonVertex") { L.Map = LayerRef::EMap::PolygonVertex; }
			else if (Map == "ByVertice" || Map == "ByVertex" || Map == "ByControlPoint") { L.Map = LayerRef::EMap::ControlPoint; }
			else if (Map == "ByPolygon") { L.Map = LayerRef::EMap::Polygon; }
			else if (Map == "AllSame") { L.Map = LayerRef::EMap::AllSame; }
			if (Ref == "IndexToDirect" || Ref == "Index")
			{
				const Node* I = E->Child(IndexName);
				if (!I || I->Props.empty()) { L.Map = LayerRef::EMap::None; return L; }
				L.Index = &I->Props[0].ArrI;
			}
			return L;
		}
	}

	ValidationReport ParseFbx(const uint8_t* Data, size_t Size, MeshData& Out, const ObjLimits& Limits)
	{
		using namespace fbx_detail;
		ValidationReport R;
		Out = MeshData();
		if (Size > Limits.MaxBytes)
		{
			R.Error("mesh.fbx.too_large", Format("The FBX file is larger than %zu MB.", Limits.MaxBytes / (1024 * 1024)));
			return R;
		}
		if (Size < 27 || std::memcmp(Data, kMagic, 20) != 0)
		{
			const bool bAscii = Size >= 5 && (std::memcmp(Data, "; FBX", 5) == 0 || std::string(reinterpret_cast<const char*>(Data), Size < 4096 ? Size : 4096).find("FBXHeaderExtension:") != std::string::npos);
			R.Error(bAscii ? "mesh.fbx.ascii" : "mesh.fbx.invalid", bAscii ? "This is an ASCII FBX file. Export it as binary FBX (the default in most tools), glTF or OBJ." : "The file is not a binary FBX file.");
			return R;
		}
		Reader Rd;
		Rd.Data = Data;
		Rd.Size = Size;
		std::memcpy(&Rd.Version, Data + 23, 4);
		Rd.MaxDecodedBytes = 8 * Limits.MaxBytes; // decompression budget
		if (Rd.Version < 7100 || Rd.Version > 7999)
		{
			R.Error("mesh.fbx.version", Format("FBX version %u is not supported; export as FBX 2011 (7.1) or newer, binary.", Rd.Version));
			return R;
		}
		Node Root;
		size_t Pos = 27;
		const size_t Footer = Rd.Version >= 7500 ? 25 : 13;
		while (Pos + Footer <= Size)
		{
			Node N;
			bool bNull = false;
			if (!Rd.ReadNode(Pos, N, bNull, 0)) { R.Error("mesh.fbx.corrupt", Rd.Error); return R; }
			if (bNull) { break; }
			Root.Children.push_back(std::move(N));
		}
		const Node* Objects = Root.Child("Objects");
		if (!Objects) { R.Error("mesh.fbx.empty", "The FBX file contains no objects."); return R; }

		// Axis system and unit (GlobalSettings). Defaults: Y up, +Z front, +X right, centimetres.
		const Node* Settings = Root.Child("GlobalSettings");
		int Up = static_cast<int>(GetP(Settings, "UpAxis", 1)), Front = static_cast<int>(GetP(Settings, "FrontAxis", 2)), Coord = static_cast<int>(GetP(Settings, "CoordAxis", 0));
		double UpSign = GetP(Settings, "UpAxisSign", 1) < 0 ? -1.0 : 1.0, FrontSign = GetP(Settings, "FrontAxisSign", 1) < 0 ? -1.0 : 1.0, CoordSign = GetP(Settings, "CoordAxisSign", 1) < 0 ? -1.0 : 1.0;
		if (Up < 0 || Up > 2 || Front < 0 || Front > 2 || Coord < 0 || Coord > 2 || Up == Front || Up == Coord || Front == Coord)
		{
			R.Warn("mesh.fbx.axes", "The file's axis settings are invalid; Y-up is assumed.");
			Up = 1; Front = 2; Coord = 0; UpSign = FrontSign = CoordSign = 1.0;
		}
		double UnitCm = GetP(Settings, "UnitScaleFactor", 1.0);
		if (!(UnitCm > 0.0) || !std::isfinite(UnitCm))
		{
			R.Warn("mesh.fbx.unit", "The file's unit scale is invalid; centimetres are assumed.");
			UnitCm = 1.0;
		}
		// Rows: component X = coord (right), Y = -front (front faces the viewer, i.e. -Y), Z = up; then file units -> metres.
		Mat4 Axis;
		for (int C = 0; C < 3; ++C)
		{
			Axis.M[0][C] = C == Coord ? CoordSign : 0.0;
			Axis.M[1][C] = C == Front ? -FrontSign : 0.0;
			Axis.M[2][C] = C == Up ? UpSign : 0.0;
		}
		const Mat4 FileToComponent = Mat4::Scale(Vec3(UnitCm / 100.0, UnitCm / 100.0, UnitCm / 100.0)) * Axis;

		// Objects by id, and the "OO" connection graph.
		std::unordered_map<int64_t, const Node*> Models;
		std::vector<const Node*> Geometries;
		bool bIgnored = false;
		for (const Node& O : Objects->Children)
		{
			if (O.Props.empty() || O.Props[0].Type != 'L') { continue; }
			if (O.Name == "Model") { Models[O.Props[0].I] = &O; }
			else if (O.Name == "Geometry" && O.Props.size() >= 3 && O.Props[2].S == "Mesh") { Geometries.push_back(&O); }
			else if (O.Name == "Material" || O.Name == "Texture" || O.Name == "Video" || O.Name == "Deformer" || O.Name == "AnimationCurve") { bIgnored = true; }
		}
		std::multimap<int64_t, int64_t> ParentsOf; // child id -> parent id
		if (const Node* Conns = Root.Child("Connections"))
		{
			for (const Node& C : Conns->Children)
			{
				if (C.Name == "C" && C.Props.size() >= 3 && C.Props[0].S == "OO" && C.Props[1].Type == 'L' && C.Props[2].Type == 'L')
				{
					ParentsOf.emplace(C.Props[1].I, C.Props[2].I);
				}
			}
		}
		auto WorldOf = [&](int64_t ModelId, bool& bOk) -> Mat4
		{
			Mat4 W;
			int64_t Id = ModelId;
			for (int Guard = 0; Guard <= kMaxDepth; ++Guard)
			{
				auto It = Models.find(Id);
				if (It == Models.end()) { return W; }
				W = ModelLocal(*It->second) * W;
				auto Up2 = ParentsOf.find(Id);
				if (Up2 == ParentsOf.end()) { return W; }
				Id = Up2->second;
			}
			bOk = false;
			return W;
		};

		for (const Node* G : Geometries)
		{
			const Node* VertsN = G->Child("Vertices");
			const Node* PolyN = G->Child("PolygonVertexIndex");
			if (!VertsN || !PolyN || VertsN->Props.empty() || PolyN->Props.empty()) { continue; }
			const std::vector<double>& Verts = VertsN->Props[0].ArrD;
			const std::vector<int64_t>& Poly = PolyN->Props[0].ArrI;
			if (Verts.size() % 3 != 0) { R.Error("mesh.fbx.corrupt", "A mesh has an incomplete vertex array."); Out = MeshData(); return R; }
			const int64_t NumCp = static_cast<int64_t>(Verts.size() / 3);
			const LayerRef Normals = Layer(G, "LayerElementNormal", "Normals", "NormalsIndex", 3);
			const LayerRef Uvs = Layer(G, "LayerElementUV", "UV", "UVIndex", 2);

			// Instances: every Model this geometry is connected to (or none -> identity).
			std::vector<Mat4> Instances;
			auto Range = ParentsOf.equal_range(G->Props[0].I);
			for (auto It = Range.first; It != Range.second; ++It)
			{
				auto M = Models.find(It->second);
				if (M == Models.end()) { continue; }
				bool bOk = true;
				const Mat4 W = WorldOf(It->second, bOk) * ModelGeometric(*M->second);
				if (!bOk || !W.IsFinite()) { R.Error("mesh.fbx.corrupt", "The model hierarchy is cyclic or invalid."); Out = MeshData(); return R; }
				Instances.push_back(W);
			}
			if (Instances.empty()) { Instances.push_back(Mat4()); }

			for (const Mat4& World : Instances)
			{
				const Mat4 Full = FileToComponent * World;
				const bool bFlip = Full.Determinant3() < 0.0;
				std::map<std::tuple<int64_t, int64_t, int64_t>, uint32_t> CornerIndex;
				std::vector<uint32_t> Polygon;
				int64_t PolygonIndex = 0;
				for (size_t K = 0; K < Poly.size(); ++K)
				{
					const bool bLast = Poly[K] < 0;
					const int64_t Cp = bLast ? ~Poly[K] : Poly[K];
					if (Cp < 0 || Cp >= NumCp) { R.Error("mesh.fbx.index", "A polygon refers to a vertex that does not exist."); Out = MeshData(); return R; }
					const int64_t Ni = Normals.Resolve(static_cast<int64_t>(K), Cp, PolygonIndex);
					const int64_t Ui = Uvs.Resolve(static_cast<int64_t>(K), Cp, PolygonIndex);
					const auto Key = std::make_tuple(Cp, Ni, Ui);
					auto It = CornerIndex.find(Key);
					uint32_t Index;
					if (It == CornerIndex.end())
					{
						Index = static_cast<uint32_t>(Out.Positions.size());
						const size_t C3 = static_cast<size_t>(Cp) * 3;
						Out.Positions.push_back(Full.TransformPoint(Vec3(Verts[C3], Verts[C3 + 1], Verts[C3 + 2])));
						Vec3 N;
						if (Ni >= 0)
						{
							const std::vector<double>& Nv = *Normals.Values;
							const size_t N3 = static_cast<size_t>(Ni) * 3;
							Full.TransformNormal(Vec3(Nv[N3], Nv[N3 + 1], Nv[N3 + 2])).TryNormalized(N);
						}
						Out.Normals.push_back(N);
						if (Ui >= 0)
						{
							const std::vector<double>& Uv = *Uvs.Values;
							Out.U.push_back(Uv[static_cast<size_t>(Ui) * 2]);
							Out.V.push_back(1.0 - Uv[static_cast<size_t>(Ui) * 2 + 1]); // FBX UV origin is bottom-left
						}
						else
						{
							Out.U.push_back(0.0);
							Out.V.push_back(0.0);
						}
						CornerIndex.emplace(Key, Index);
						if (Out.Positions.size() > Limits.MaxTriangles * 3)
						{
							R.Error("mesh.fbx.too_many_triangles", Format("The model has more than %zu triangles; simplify it first.", Limits.MaxTriangles));
							Out = MeshData();
							return R;
						}
					}
					else
					{
						Index = It->second;
					}
					Polygon.push_back(Index);
					if (bLast)
					{
						for (size_t T = 1; T + 1 < Polygon.size(); ++T)
						{
							Out.Indices.push_back(Polygon[0]);
							Out.Indices.push_back(bFlip ? Polygon[T + 1] : Polygon[T]);
							Out.Indices.push_back(bFlip ? Polygon[T] : Polygon[T + 1]);
						}
						Polygon.clear();
						++PolygonIndex;
						if (Out.NumTriangles() > Limits.MaxTriangles)
						{
							R.Error("mesh.fbx.too_many_triangles", Format("The model has more than %zu triangles; simplify it first.", Limits.MaxTriangles));
							Out = MeshData();
							return R;
						}
					}
				}
			}
		}
		if (bIgnored) { R.Info("mesh.fbx.ignored", "Materials, textures, animation and skinning are ignored; the model is shown with the instrument material."); }
		FinalizeMesh(Out, Limits, R, "mesh.fbx", "Check the export units and scale (the file's unit setting is applied).");
		return R;
	}
}
