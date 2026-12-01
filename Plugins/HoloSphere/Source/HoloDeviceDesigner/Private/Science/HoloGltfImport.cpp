// glTF 2.0 geometry reader (Khronos glTF 2.0 specification): .gltf (JSON + external or data-URI buffers) and .glb.
#include "Science/HoloMeshImport.h"

#include "HoloMeshMath.h"
#include "HoloMiniJson.h"

#include <cmath>
#include <cstring>
#include <set>

namespace holo::mesh
{
	namespace gltf_detail
	{
		using json::Value;
		using detail::Mat4;

		constexpr uint32_t kGlbMagic = 0x46546C67u;  // "glTF"
		constexpr uint32_t kChunkJson = 0x4E4F534Au; // "JSON"
		constexpr uint32_t kChunkBin = 0x004E4942u;  // "BIN\0"
		constexpr int kMaxNodeDepth = 64;

		uint32_t ReadU32(const uint8_t* P) { uint32_t V; std::memcpy(&V, P, 4); return V; } // glTF is little-endian, as is every supported platform

		bool DecodeBase64(const std::string& In, size_t Start, std::vector<uint8_t>& Out)
		{
			auto Val = [](char C) -> int
			{
				if (C >= 'A' && C <= 'Z') { return C - 'A'; }
				if (C >= 'a' && C <= 'z') { return C - 'a' + 26; }
				if (C >= '0' && C <= '9') { return C - '0' + 52; }
				if (C == '+' || C == '-') { return 62; }
				if (C == '/' || C == '_') { return 63; }
				return -1;
			};
			uint32_t Acc = 0;
			int Bits = 0;
			for (size_t I = Start; I < In.size(); ++I)
			{
				const char C = In[I];
				if (C == '=') { break; }
				if (C == ' ' || C == '\n' || C == '\r' || C == '\t') { continue; }
				const int V = Val(C);
				if (V < 0) { return false; }
				Acc = (Acc << 6) | static_cast<uint32_t>(V);
				Bits += 6;
				if (Bits >= 8)
				{
					Bits -= 8;
					Out.push_back(static_cast<uint8_t>((Acc >> Bits) & 0xFFu));
				}
			}
			return true;
		}

		std::string PercentDecode(const std::string& S)
		{
			std::string Out;
			for (size_t I = 0; I < S.size(); ++I)
			{
				auto Hex = [](char C) { return (C >= '0' && C <= '9') ? C - '0' : (C >= 'a' && C <= 'f') ? C - 'a' + 10 : (C >= 'A' && C <= 'F') ? C - 'A' + 10 : -1; };
				if (S[I] == '%' && I + 2 < S.size() && Hex(S[I + 1]) >= 0 && Hex(S[I + 2]) >= 0)
				{
					Out += static_cast<char>(Hex(S[I + 1]) * 16 + Hex(S[I + 2]));
					I += 2;
				}
				else { Out += S[I]; }
			}
			return Out;
		}

		int ComponentCount(const std::string& Type)
		{
			if (Type == "SCALAR") { return 1; }
			if (Type == "VEC2") { return 2; }
			if (Type == "VEC3") { return 3; }
			if (Type == "VEC4") { return 4; }
			if (Type == "MAT2") { return 4; }
			if (Type == "MAT3") { return 9; }
			if (Type == "MAT4") { return 16; }
			return 0;
		}

		int ComponentSize(int64_t ComponentType)
		{
			switch (ComponentType)
			{
			case 5120: case 5121: return 1;
			case 5122: case 5123: return 2;
			case 5125: case 5126: return 4;
			default: return 0;
			}
		}

		double ReadComponent(const uint8_t* P, int64_t ComponentType, bool bNormalized)
		{
			switch (ComponentType)
			{
			case 5120: { int8_t V; std::memcpy(&V, P, 1); return bNormalized ? std::fmax(V / 127.0, -1.0) : V; }
			case 5121: { uint8_t V; std::memcpy(&V, P, 1); return bNormalized ? V / 255.0 : V; }
			case 5122: { int16_t V; std::memcpy(&V, P, 2); return bNormalized ? std::fmax(V / 32767.0, -1.0) : V; }
			case 5123: { uint16_t V; std::memcpy(&V, P, 2); return bNormalized ? V / 65535.0 : V; }
			case 5125: { uint32_t V; std::memcpy(&V, P, 4); return V; }
			default: { float V; std::memcpy(&V, P, 4); return V; }
			}
		}

		struct Doc
		{
			Value Root;
			std::vector<std::vector<uint8_t>> Buffers;
			ValidationReport* R = nullptr;

			const Value* Array(const char* Key) const
			{
				const Value* A = Root.Find(Key);
				return A && A->IsArray() ? A : nullptr;
			}
			const Value* Item(const char* Key, int64_t Index) const
			{
				const Value* A = Array(Key);
				if (!A || Index < 0 || static_cast<size_t>(Index) >= A->Items.size() || !A->Items[static_cast<size_t>(Index)].IsObject()) { return nullptr; }
				return &A->Items[static_cast<size_t>(Index)];
			}
			bool Bad(const std::string& Message) { R->Error("mesh.gltf.invalid", Message); return false; }

			/** Reads an accessor into Out (Count x Components doubles). Components must match Expected (0 = any). */
			bool ReadAccessor(int64_t Index, int Expected, std::vector<double>& Out, int& Components, size_t MaxCount)
			{
				const Value* A = Item("accessors", Index);
				if (!A) { return Bad(Format("Accessor %lld does not exist.", static_cast<long long>(Index))); }
				if (A->Find("sparse"))
				{
					R->Error("mesh.gltf.sparse", "Sparse accessors are not supported; export the model without sparse data (for example without morph targets).");
					return false;
				}
				int64_t Count = 0, ComponentType = 0, ViewIndex = -1, Offset = 0;
				if (!A->GetIndex("count", Count, -1) || Count < 0 || !A->GetIndex("componentType", ComponentType, -1) || !A->GetIndex("bufferView", ViewIndex, -1) || !A->GetIndex("byteOffset", Offset, 0))
				{
					return Bad(Format("Accessor %lld has an invalid count, componentType, bufferView or byteOffset.", static_cast<long long>(Index)));
				}
				Components = ComponentCount(A->GetString("type"));
				const int CompSize = ComponentSize(ComponentType);
				if (Components == 0 || CompSize == 0) { return Bad(Format("Accessor %lld has an unknown type or component type.", static_cast<long long>(Index))); }
				if (Expected != 0 && Components != Expected) { return Bad(Format("Accessor %lld has %d components where %d are required.", static_cast<long long>(Index), Components, Expected)); }
				if (static_cast<size_t>(Count) > MaxCount)
				{
					R->Error("mesh.gltf.too_many_vertices", Format("The model has more than %zu vertices or indices in one primitive; simplify it first.", MaxCount));
					return false;
				}
				const Value* NormV = A->Find("normalized");
				const bool bNormalized = NormV && NormV->Type == Value::EType::Bool && NormV->Bool;
				Out.assign(static_cast<size_t>(Count) * static_cast<size_t>(Components), 0.0);
				if (ViewIndex < 0 || Count == 0) { return true; } // no buffer view: all zeros (spec 3.6.2.3)
				const Value* V = Item("bufferViews", ViewIndex);
				if (!V) { return Bad(Format("Buffer view %lld does not exist.", static_cast<long long>(ViewIndex))); }
				int64_t BufIndex = -1, ViewOffset = 0, ViewLength = -1, Stride = 0;
				if (!V->GetIndex("buffer", BufIndex, -1) || !V->GetIndex("byteOffset", ViewOffset, 0) || !V->GetIndex("byteLength", ViewLength, -1) || !V->GetIndex("byteStride", Stride, 0) || BufIndex < 0 || ViewLength < 0)
				{
					return Bad(Format("Buffer view %lld is incomplete.", static_cast<long long>(ViewIndex)));
				}
				if (static_cast<size_t>(BufIndex) >= Buffers.size()) { return Bad(Format("Buffer %lld does not exist.", static_cast<long long>(BufIndex))); }
				const std::vector<uint8_t>& Buf = Buffers[static_cast<size_t>(BufIndex)];
				if (static_cast<uint64_t>(ViewOffset) + static_cast<uint64_t>(ViewLength) > Buf.size()) { return Bad(Format("Buffer view %lld lies outside its buffer.", static_cast<long long>(ViewIndex))); }
				const uint64_t ElemSize = static_cast<uint64_t>(Components) * static_cast<uint64_t>(CompSize);
				const uint64_t StrideBytes = Stride > 0 ? static_cast<uint64_t>(Stride) : ElemSize;
				if (StrideBytes < ElemSize) { return Bad(Format("Buffer view %lld has a stride smaller than its elements.", static_cast<long long>(ViewIndex))); }
				const uint64_t Needed = static_cast<uint64_t>(Offset) + StrideBytes * static_cast<uint64_t>(Count - 1) + ElemSize;
				if (Needed > static_cast<uint64_t>(ViewLength)) { return Bad(Format("Accessor %lld reads past the end of its buffer view.", static_cast<long long>(Index))); }
				const uint8_t* Base = Buf.data() + ViewOffset + Offset;
				for (int64_t I = 0; I < Count; ++I)
				{
					const uint8_t* E = Base + StrideBytes * static_cast<uint64_t>(I);
					for (int C = 0; C < Components; ++C)
					{
						Out[static_cast<size_t>(I) * static_cast<size_t>(Components) + static_cast<size_t>(C)] = ReadComponent(E + C * CompSize, ComponentType, bNormalized);
					}
				}
				return true;
			}
		};

		Mat4 NodeLocal(const Value& Node, bool& bOk)
		{
			bOk = true;
			if (const Value* M = Node.Find("matrix"))
			{
				if (!M->IsArray() || M->Items.size() != 16) { bOk = false; return Mat4(); }
				Mat4 R;
				for (int C = 0; C < 4; ++C)
				{
					for (int Rw = 0; Rw < 4; ++Rw)
					{
						const Value& E = M->Items[static_cast<size_t>(C * 4 + Rw)]; // column-major
						if (!E.IsNumber()) { bOk = false; return Mat4(); }
						R.M[Rw][C] = E.Number;
					}
				}
				return R;
			}
			auto Vec = [&](const char* Key, size_t N, const double* Default, double* Out)
			{
				const Value* V = Node.Find(Key);
				for (size_t I = 0; I < N; ++I) { Out[I] = Default[I]; }
				if (!V) { return; }
				if (!V->IsArray() || V->Items.size() != N) { bOk = false; return; }
				for (size_t I = 0; I < N; ++I)
				{
					if (!V->Items[I].IsNumber()) { bOk = false; return; }
					Out[I] = V->Items[I].Number;
				}
			};
			const double Zero[3] = { 0, 0, 0 }, One[3] = { 1, 1, 1 }, Unit[4] = { 0, 0, 0, 1 };
			double T[3], Q[4], S[3];
			Vec("translation", 3, Zero, T);
			Vec("rotation", 4, Unit, Q);
			Vec("scale", 3, One, S);
			return Mat4::Translation(Vec3(T[0], T[1], T[2])) * Mat4::Quaternion(Q[0], Q[1], Q[2], Q[3]) * Mat4::Scale(Vec3(S[0], S[1], S[2]));
		}

		struct Builder
		{
			Doc& D;
			MeshData& Out;
			const ObjLimits& Limits;
			ValidationReport& R;
			bool bWarnedMode = false;
			// glTF (+Y up, front +Z) -> component frame (+Z up, front -Y): (x, y, z) -> (x, -z, y), a proper rotation.
			Mat4 Axis = []() { Mat4 A; A.M[1][1] = 0; A.M[1][2] = -1; A.M[2][1] = 1; A.M[2][2] = 0; return A; }();

			bool AddPrimitive(const Value& Prim, const Mat4& World)
			{
				int64_t Mode = 4;
				if (!Prim.GetIndex("mode", Mode, 4) || Mode > 6) { return D.Bad("A primitive has an invalid mode."); }
				if (Mode < 4)
				{
					if (!bWarnedMode) { R.Warn("mesh.gltf.not_triangles", "Points and lines in the file are skipped; only triangles are shown."); bWarnedMode = true; }
					return true;
				}
				const Value* Attr = Prim.Find("attributes");
				int64_t PosIdx = -1, NrmIdx = -1, UvIdx = -1, IdxIdx = -1;
				if (!Attr || !Attr->IsObject() || !Attr->GetIndex("POSITION", PosIdx, -1) || PosIdx < 0) { return D.Bad("A mesh primitive has no POSITION attribute."); }
				if (!Attr->GetIndex("NORMAL", NrmIdx, -1) || !Attr->GetIndex("TEXCOORD_0", UvIdx, -1) || !Prim.GetIndex("indices", IdxIdx, -1)) { return D.Bad("A mesh primitive has an invalid attribute or indices reference."); }
				const size_t MaxVerts = Limits.MaxTriangles * 3;
				std::vector<double> Pos, Nrm, Uv, Idx;
				int Comp = 0;
				if (!D.ReadAccessor(PosIdx, 3, Pos, Comp, MaxVerts)) { return false; }
				const size_t NumV = Pos.size() / 3;
				if (NrmIdx >= 0 && (!D.ReadAccessor(NrmIdx, 3, Nrm, Comp, MaxVerts) || Nrm.size() != Pos.size())) { return R.HasErrors() ? false : D.Bad("NORMAL and POSITION counts differ."); }
				if (UvIdx >= 0 && (!D.ReadAccessor(UvIdx, 2, Uv, Comp, MaxVerts) || Uv.size() != NumV * 2)) { return R.HasErrors() ? false : D.Bad("TEXCOORD_0 and POSITION counts differ."); }
				std::vector<uint32_t> Corner;
				if (IdxIdx >= 0)
				{
					if (!D.ReadAccessor(IdxIdx, 1, Idx, Comp, MaxVerts * 2)) { return false; }
					Corner.reserve(Idx.size());
					for (double V : Idx)
					{
						if (!(V >= 0) || V >= static_cast<double>(NumV)) { return D.Bad("A primitive's index refers to a vertex that does not exist."); }
						Corner.push_back(static_cast<uint32_t>(V));
					}
				}
				else
				{
					Corner.resize(NumV);
					for (size_t I = 0; I < NumV; ++I) { Corner[I] = static_cast<uint32_t>(I); }
				}
				const Mat4 Full = Axis * World;
				const bool bFlip = Full.Determinant3() < 0.0;
				const uint32_t Base = static_cast<uint32_t>(Out.Positions.size());
				for (size_t I = 0; I < NumV; ++I)
				{
					Out.Positions.push_back(Full.TransformPoint(Vec3(Pos[I * 3], Pos[I * 3 + 1], Pos[I * 3 + 2])));
					Vec3 N;
					if (!Nrm.empty())
					{
						const Vec3 Tn = Full.TransformNormal(Vec3(Nrm[I * 3], Nrm[I * 3 + 1], Nrm[I * 3 + 2])); // inverse transpose: also right for mirrors
						Tn.TryNormalized(N);
					}
					Out.Normals.push_back(N);
					Out.U.push_back(Uv.empty() ? 0.0 : Uv[I * 2]);
					Out.V.push_back(Uv.empty() ? 0.0 : Uv[I * 2 + 1]); // glTF UV origin is already top-left
				}
				auto Tri = [&](uint32_t A, uint32_t B, uint32_t C)
				{
					if (A == B || B == C || A == C) { return; } // degenerate (strip joins)
					Out.Indices.push_back(Base + A);
					Out.Indices.push_back(Base + (bFlip ? C : B));
					Out.Indices.push_back(Base + (bFlip ? B : C));
				};
				const size_t N = Corner.size();
				if (Mode == 4)
				{
					for (size_t I = 0; I + 2 < N; I += 3) { Tri(Corner[I], Corner[I + 1], Corner[I + 2]); }
				}
				else if (Mode == 5)
				{
					for (size_t I = 0; I + 2 < N; ++I)
					{
						if (I % 2 == 0) { Tri(Corner[I], Corner[I + 1], Corner[I + 2]); }
						else { Tri(Corner[I + 1], Corner[I], Corner[I + 2]); }
					}
				}
				else
				{
					for (size_t I = 1; I + 1 < N; ++I) { Tri(Corner[I], Corner[I + 1], Corner[0]); }
				}
				if (Out.NumTriangles() > Limits.MaxTriangles)
				{
					R.Error("mesh.gltf.too_many_triangles", Format("The model has more than %zu triangles; simplify it first.", Limits.MaxTriangles));
					return false;
				}
				return true;
			}

			bool AddMesh(int64_t MeshIndex, const Mat4& World)
			{
				const Value* M = D.Item("meshes", MeshIndex);
				if (!M) { return D.Bad(Format("Mesh %lld does not exist.", static_cast<long long>(MeshIndex))); }
				const Value* Prims = M->Find("primitives");
				if (!Prims || !Prims->IsArray()) { return D.Bad("A mesh has no primitives."); }
				for (const Value& P : Prims->Items)
				{
					if (!P.IsObject() || !AddPrimitive(P, World)) { return R.HasErrors() ? false : D.Bad("A mesh primitive is not an object."); }
				}
				return true;
			}

			bool AddNode(int64_t NodeIndex, const Mat4& Parent, int Depth, std::set<int64_t>& Path)
			{
				if (Depth > kMaxNodeDepth || Path.count(NodeIndex)) { return D.Bad("The node hierarchy is cyclic or deeper than 64 levels."); }
				const Value* N = D.Item("nodes", NodeIndex);
				if (!N) { return D.Bad(Format("Node %lld does not exist.", static_cast<long long>(NodeIndex))); }
				bool bOk = true;
				const Mat4 World = Parent * NodeLocal(*N, bOk);
				if (!bOk || !World.IsFinite()) { return D.Bad(Format("Node %lld has an invalid transform.", static_cast<long long>(NodeIndex))); }
				int64_t MeshIndex = -1;
				if (!N->GetIndex("mesh", MeshIndex, -1)) { return D.Bad("A node has an invalid mesh reference."); }
				if (MeshIndex >= 0 && !AddMesh(MeshIndex, World)) { return false; }
				Path.insert(NodeIndex);
				if (const Value* Children = N->Find("children"))
				{
					if (!Children->IsArray()) { return D.Bad("A node's children are not an array."); }
					for (const Value& C : Children->Items)
					{
						if (!C.IsNumber() || C.Number < 0) { return D.Bad("A node has an invalid child reference."); }
						if (!AddNode(static_cast<int64_t>(C.Number), World, Depth + 1, Path)) { return false; }
					}
				}
				Path.erase(NodeIndex);
				return true;
			}
		};

		bool IsGeometryNeutralExtension(const std::string& E)
		{
			static const char* Prefixes[] = { "KHR_materials_", "KHR_texture_", "EXT_texture_", "KHR_lights_", "MSFT_texture_", "EXT_lights_" };
			for (const char* P : Prefixes) { if (E.rfind(P, 0) == 0) { return true; } }
			return E == "KHR_mesh_quantization"; // handled: integer and normalised attributes are read generically
		}
	}

	ValidationReport ParseGltf(const uint8_t* Data, size_t Size, const ResourceResolver& Resolve, MeshData& Out, const ObjLimits& Limits)
	{
		using namespace gltf_detail;
		ValidationReport R;
		Out = MeshData();
		if (Size > Limits.MaxBytes)
		{
			R.Error("mesh.gltf.too_large", Format("The glTF file is larger than %zu MB.", Limits.MaxBytes / (1024 * 1024)));
			return R;
		}
		Doc D;
		D.R = &R;
		const char* JsonBegin = reinterpret_cast<const char*>(Data);
		size_t JsonSize = Size;
		const uint8_t* Bin = nullptr;
		size_t BinSize = 0;
		bool bGlb = false;
		if (Size >= 12 && ReadU32(Data) == kGlbMagic)
		{
			bGlb = true;
			const uint32_t Version = ReadU32(Data + 4), Length = ReadU32(Data + 8);
			if (Version != 2) { R.Error("mesh.gltf.version", Format("This is a glTF %u binary file; only glTF 2.0 is supported.", Version)); return R; }
			if (Length > Size || Length < 20) { R.Error("mesh.gltf.invalid", "The .glb file is truncated."); return R; }
			size_t Pos = 12;
			const uint32_t JLen = ReadU32(Data + Pos), JType = ReadU32(Data + Pos + 4);
			if (JType != kChunkJson || Pos + 8 + static_cast<size_t>(JLen) > Length) { R.Error("mesh.gltf.invalid", "The .glb file does not start with a valid JSON chunk."); return R; }
			JsonBegin = reinterpret_cast<const char*>(Data + Pos + 8);
			JsonSize = JLen;
			Pos += 8 + static_cast<size_t>(JLen);
			if (Pos + 8 <= Length)
			{
				const uint32_t BLen = ReadU32(Data + Pos), BType = ReadU32(Data + Pos + 4);
				if (BType == kChunkBin)
				{
					if (Pos + 8 + static_cast<size_t>(BLen) > Length) { R.Error("mesh.gltf.invalid", "The .glb binary chunk is truncated."); return R; }
					Bin = Data + Pos + 8;
					BinSize = BLen;
				}
			}
		}
		std::string JsonError;
		if (!json::Reader(JsonBegin, JsonSize).Parse(D.Root, JsonError) || !D.Root.IsObject())
		{
			R.Error("mesh.gltf.json", "The glTF JSON is invalid: " + (JsonError.empty() ? std::string("the document is not an object.") : JsonError));
			return R;
		}
		const Value* Asset = D.Root.Find("asset");
		const std::string Version = Asset ? Asset->GetString("version") : std::string();
		if (Version.empty() || Version[0] != '2')
		{
			R.Error("mesh.gltf.version", Version.empty() ? "The file has no glTF asset version; only glTF 2.0 is supported." : "Only glTF 2.0 is supported (this file is version " + Version + ").");
			return R;
		}
		if (const Value* Req = D.Root.Find("extensionsRequired"))
		{
			for (const Value& E : Req->Items)
			{
				if (!E.IsString()) { continue; }
				if (E.String == "KHR_draco_mesh_compression" || E.String == "EXT_meshopt_compression")
				{
					R.Error("mesh.gltf.compressed", "The model uses " + E.String + " geometry compression, which cannot be read; export it again without mesh compression.");
					return R;
				}
				if (!IsGeometryNeutralExtension(E.String))
				{
					R.Error("mesh.gltf.extension", "The model requires the glTF extension " + E.String + ", which is not supported.");
					return R;
				}
			}
		}
		// Buffers
		if (const Value* Bufs = D.Array("buffers"))
		{
			size_t Total = 0;
			for (size_t I = 0; I < Bufs->Items.size(); ++I)
			{
				const Value& B = Bufs->Items[I];
				int64_t Len = -1;
				if (!B.IsObject() || !B.GetIndex("byteLength", Len, -1) || Len < 0) { R.Error("mesh.gltf.invalid", Format("Buffer %zu has no valid byteLength.", I)); return R; }
				std::vector<uint8_t> Bytes;
				const std::string Uri = B.GetString("uri");
				if (Uri.empty())
				{
					if (!bGlb || I != 0 || !Bin) { R.Error("mesh.gltf.invalid", Format("Buffer %zu has no data.", I)); return R; }
					Bytes.assign(Bin, Bin + BinSize);
				}
				else if (Uri.rfind("data:", 0) == 0)
				{
					const size_t Comma = Uri.find(";base64,");
					if (Comma == std::string::npos || !DecodeBase64(Uri, Comma + 8, Bytes)) { R.Error("mesh.gltf.uri", Format("Buffer %zu has a data URI that is not valid base64.", I)); return R; }
				}
				else
				{
					std::string Err;
					if (!Resolve) { R.Error("mesh.gltf.external", "The model refers to external buffer files, which cannot be read here."); return R; }
					if (!Resolve(PercentDecode(Uri), Bytes, Err)) { R.Error("mesh.gltf.external", Err.empty() ? "The buffer file '" + Uri + "' could not be read." : Err); return R; }
				}
				if (Bytes.size() < static_cast<size_t>(Len)) { R.Error("mesh.gltf.invalid", Format("Buffer %zu is shorter than its byteLength.", I)); return R; }
				Total += Bytes.size();
				if (Total > Limits.MaxBytes) { R.Error("mesh.gltf.too_large", Format("The model's buffers exceed %zu MB.", Limits.MaxBytes / (1024 * 1024))); return R; }
				D.Buffers.push_back(std::move(Bytes));
			}
		}
		// Scene graph
		Builder B{ D, Out, Limits, R };
		std::vector<int64_t> Roots;
		int64_t SceneIndex = -1;
		if (!D.Root.GetIndex("scene", SceneIndex, -1)) { R.Error("mesh.gltf.invalid", "The default scene index is invalid."); return R; }
		const Value* Scenes = D.Array("scenes");
		if (SceneIndex < 0 && Scenes && !Scenes->Items.empty()) { SceneIndex = 0; }
		if (SceneIndex >= 0)
		{
			const Value* S = D.Item("scenes", SceneIndex);
			if (!S) { R.Error("mesh.gltf.invalid", "The default scene does not exist."); return R; }
			if (const Value* Nodes = S->Find("nodes"))
			{
				for (const Value& N : Nodes->Items)
				{
					if (!N.IsNumber() || N.Number < 0) { R.Error("mesh.gltf.invalid", "A scene refers to an invalid node."); return R; }
					Roots.push_back(static_cast<int64_t>(N.Number));
				}
			}
		}
		else if (const Value* Nodes = D.Array("nodes"))
		{
			// No scene: every node that is nobody's child is a root.
			std::vector<bool> IsChild(Nodes->Items.size(), false);
			for (const Value& N : Nodes->Items)
			{
				if (const Value* C = N.Find("children"))
				{
					for (const Value& I : C->Items) { if (I.IsNumber() && I.Number >= 0 && I.Number < static_cast<double>(IsChild.size())) { IsChild[static_cast<size_t>(I.Number)] = true; } }
				}
			}
			for (size_t I = 0; I < IsChild.size(); ++I) { if (!IsChild[I]) { Roots.push_back(static_cast<int64_t>(I)); } }
		}
		if (Roots.empty() && D.Array("meshes"))
		{
			// No nodes at all: show every mesh untransformed.
			for (size_t I = 0; I < D.Array("meshes")->Items.size(); ++I)
			{
				if (!B.AddMesh(static_cast<int64_t>(I), Mat4())) { Out = MeshData(); return R; }
			}
		}
		for (int64_t Root : Roots)
		{
			std::set<int64_t> Path;
			if (!B.AddNode(Root, Mat4(), 0, Path)) { Out = MeshData(); return R; }
		}
		if (D.Root.Find("materials") || D.Root.Find("textures") || D.Root.Find("animations") || D.Root.Find("skins"))
		{
			R.Info("mesh.gltf.ignored", "Materials, textures, animation and skinning are ignored; the model is shown with the instrument material.");
		}
		FinalizeMesh(Out, Limits, R, "mesh.gltf", "glTF is defined in metres: scale the model in the authoring tool.");
		return R;
	}
}
