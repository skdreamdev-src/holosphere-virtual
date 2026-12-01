#include "Science/HoloCghScenes.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace holo::cgh
{
	namespace scene_detail
	{
		constexpr double kPi = 3.14159265358979323846;

		enum class EKind { Ellipse, Tube, Poly };

		struct Prim
		{
			EKind Kind = EKind::Ellipse;
			double V = 1.0;        // brightness painted where the shape covers the pixel
			double Outline = 0.0;  // dark rim drawn first (ellipses and tubes), in scene units
			int Group = 0;         // parts of one animal: all rims first, then all fills (no seams inside the animal)
			double A[8] = {};      // ellipse: cx cy rx ry angle | tube: x0 y0 cx cy x1 y1 r0 r1
			std::vector<double> Pts; // polygon: x0 y0 x1 y1 ...
		};

		/** Scene units: x 0..1 left to right, y 0..1 bottom to top. A transform places reusable animals. */
		struct Scene
		{
			std::vector<Prim> P;
			double Cx = 0, Cy = 0, S = 1, Ox = 0, Oy = 0;
			int Group = 0, NextGroup = 1;
			void Begin() { Group = NextGroup++; }
			void End() { Group = 0; }
			bool bFlip = false;

			double X(double x) const { const double D = (x - Cx) * S; return Ox + (bFlip ? -D : D); }
			double Y(double y) const { return Oy + (y - Cy) * S; }

			void Ell(double cx, double cy, double rx, double ry, double deg, double v, double outline = 0.0)
			{
				Prim p;
				p.Kind = EKind::Ellipse;
				p.V = v;
				p.Outline = outline * S;
				const double a = deg * kPi / 180.0;
				const double A[8] = { X(cx), Y(cy), rx * S, ry * S, bFlip ? -a : a, 0, 0, 0 };
				std::copy(A, A + 8, p.A);
				p.Group = Group;
				P.push_back(p);
			}
			void Tube(double x0, double y0, double cx, double cy, double x1, double y1, double r0, double r1, double v, double outline = 0.0)
			{
				Prim p;
				p.Kind = EKind::Tube;
				p.V = v;
				p.Outline = outline * S;
				const double A[8] = { X(x0), Y(y0), X(cx), Y(cy), X(x1), Y(y1), r0 * S, r1 * S };
				std::copy(A, A + 8, p.A);
				p.Group = Group;
				P.push_back(p);
			}
			void Line(double x0, double y0, double x1, double y1, double r0, double r1, double v, double outline = 0.0)
			{
				Tube(x0, y0, (x0 + x1) / 2, (y0 + y1) / 2, x1, y1, r0, r1, v, outline);
			}
			void Poly(std::initializer_list<double> xy, double v)
			{
				Prim p;
				p.Kind = EKind::Poly;
				p.V = v;
				const double* It = xy.begin();
				for (size_t i = 0; i + 1 < xy.size(); i += 2) { p.Pts.push_back(X(It[i])); p.Pts.push_back(Y(It[i + 1])); }
				p.Group = Group;
				P.push_back(p);
			}
		};

		// --- animals (drawn facing as in the wild-world scene; reused with a transform) ------------------------------

		void TRex(Scene& s, double v)
		{
			s.Begin();
			const double o = 0.007, far = v * 0.78;
			s.Ell(0.665, 0.31, 0.035, 0.05, -15, far, o);                               // far thigh
			s.Tube(0.67, 0.28, 0.665, 0.22, 0.655, 0.135, 0.017, 0.012, far, o);       // far shin
			s.Ell(0.648, 0.128, 0.03, 0.009, 0, far, o);                                // far foot
			s.Tube(0.72, 0.385, 0.82, 0.37, 0.93, 0.29, 0.045, 0.005, v, o);           // tail
			s.Ell(0.64, 0.38, 0.095, 0.06, -12, v, o);                                  // body
			s.Tube(0.565, 0.405, 0.54, 0.43, 0.525, 0.45, 0.032, 0.026, v, o);         // neck
			s.Ell(0.49, 0.465, 0.055, 0.032, -8, v, o);                                 // head
			s.Poly({ 0.442, 0.452, 0.52, 0.448, 0.442, 0.438 }, 0.0);                   // open mouth
			s.Tube(0.53, 0.44, 0.49, 0.425, 0.447, 0.43, 0.013, 0.008, v, 0.004);      // lower jaw
			s.Tube(0.575, 0.385, 0.565, 0.365, 0.55, 0.355, 0.007, 0.004, v, 0.004);   // small arm
			s.Ell(0.69, 0.335, 0.045, 0.06, -20, v, o);                                 // near thigh
			s.Tube(0.70, 0.29, 0.695, 0.21, 0.685, 0.125, 0.02, 0.014, v, o);          // near shin
			s.Ell(0.675, 0.118, 0.035, 0.01, 0, v, o);                                  // near foot
			s.Ell(0.505, 0.477, 0.006, 0.006, 0, 0.0);                                  // eye
			s.End();
		}

		void Sauropod(Scene& s, double v)
		{
			s.Begin();
			const double o = 0.006, far = v * 0.78;
			s.Tube(0.315, 0.33, 0.315, 0.25, 0.312, 0.19, 0.019, 0.016, far, o);       // far legs
			s.Tube(0.215, 0.33, 0.214, 0.25, 0.21, 0.19, 0.021, 0.017, far, o);
			s.Tube(0.16, 0.37, 0.07, 0.33, 0.015, 0.24, 0.04, 0.004, v, o);            // tail
			s.Ell(0.26, 0.37, 0.115, 0.07, 5, v, o);                                    // body
			s.Tube(0.355, 0.40, 0.43, 0.47, 0.445, 0.66, 0.032, 0.015, v, o);          // long neck
			s.Ell(0.462, 0.672, 0.03, 0.016, 10, v, o);                                 // head
			s.Tube(0.345, 0.32, 0.347, 0.25, 0.35, 0.185, 0.021, 0.018, v, o);         // near legs
			s.Tube(0.185, 0.32, 0.183, 0.25, 0.18, 0.185, 0.024, 0.019, v, o);
			s.Ell(0.468, 0.678, 0.004, 0.004, 0, 0.0);                                  // eye
			s.End();
		}

		void Triceratops(Scene& s, double v)
		{
			s.Begin();
			const double o = 0.006, far = v * 0.78;
			s.Tube(0.34, 0.12, 0.345, 0.09, 0.35, 0.055, 0.014, 0.013, far, o);        // far legs
			s.Tube(0.235, 0.12, 0.235, 0.09, 0.235, 0.055, 0.015, 0.014, far, o);
			s.Tube(0.21, 0.155, 0.17, 0.14, 0.13, 0.11, 0.022, 0.004, v, o);           // tail
			s.Ell(0.29, 0.15, 0.08, 0.048, 0, v, o);                                    // body
			s.Ell(0.375, 0.178, 0.032, 0.05, -25, v * 0.82, o);                         // frill
			s.Ell(0.40, 0.145, 0.035, 0.024, -10, v, o);                                // head
			s.Poly({ 0.392, 0.166, 0.458, 0.21, 0.404, 0.155 }, v);                     // brow horns
			s.Poly({ 0.382, 0.170, 0.44, 0.222, 0.394, 0.160 }, v * 0.85);
			s.Poly({ 0.424, 0.155, 0.446, 0.178, 0.433, 0.148 }, v);                    // nose horn
			s.Poly({ 0.43, 0.142, 0.448, 0.128, 0.424, 0.127 }, v);                     // beak
			s.Tube(0.335, 0.12, 0.333, 0.09, 0.33, 0.05, 0.016, 0.015, v, o);          // near legs
			s.Tube(0.25, 0.12, 0.248, 0.09, 0.245, 0.05, 0.017, 0.016, v, o);
			s.Ell(0.405, 0.152, 0.004, 0.004, 0, 0.0);                                  // eye
			s.End();
		}

		void Pterosaur(Scene& s, double x, double y, double k, double v)
		{
			auto P = [&](double dx, double dy) { return std::pair<double, double>(x + dx * k, y + dy * k); };
			const auto a = P(-0.075, 0.012), b = P(-0.035, 0.03), c = P(-0.01, 0.005), d = P(0.0, 0.0), e = P(0.01, 0.005), f = P(0.035, 0.03),
				g = P(0.075, 0.012), h = P(0.02, -0.004), i = P(0.0, -0.012), j = P(-0.02, -0.004);
			s.Poly({ a.first, a.second, b.first, b.second, c.first, c.second, d.first, d.second, e.first, e.second, f.first, f.second,
				g.first, g.second, h.first, h.second, i.first, i.second, j.first, j.second }, v);
			s.Tube(x, y, x + 0.02 * k, y, x + 0.035 * k, y - 0.004 * k, 0.006 * k, 0.002 * k, v);   // head and beak
			s.Poly({ x + 0.005 * k, y + 0.002 * k, x - 0.012 * k, y + 0.012 * k, x + 0.01 * k, y + 0.006 * k }, v); // crest
		}

		void Palm(Scene& s, double bx, double by, double tx, double ty, double v)
		{
			s.Tube(bx, by, (bx + tx) / 2 - 0.01, (by + ty) / 2, tx, ty, 0.013, 0.009, v);
			const double F[5][4] = { { -0.08, -0.03, -0.05, 0.03 }, { 0.08, -0.04, 0.05, 0.04 }, { -0.04, 0.06, -0.03, 0.07 }, { 0.05, 0.07, 0.03, 0.08 }, { 0.0, 0.09, 0.01, 0.06 } };
			for (const auto& f : F) { s.Tube(tx, ty, tx + f[2], ty + f[3], tx + f[0], ty + f[1], 0.009, 0.002, v); }
		}

		void Elephant(Scene& s, double v)
		{
			s.Begin();
			const double o = 0.007, far = v * 0.78;
			s.Tube(0.36, 0.26, 0.36, 0.18, 0.36, 0.10, 0.03, 0.028, far, o);           // far legs
			s.Tube(0.20, 0.26, 0.20, 0.18, 0.20, 0.10, 0.032, 0.03, far, o);
			s.Tube(0.15, 0.31, 0.14, 0.27, 0.135, 0.235, 0.004, 0.003, v);              // tail
			s.Ell(0.28, 0.30, 0.13, 0.095, 0, v, o);                                    // body
			s.Ell(0.40, 0.34, 0.06, 0.065, 0, v, o);                                    // head
			s.Ell(0.372, 0.335, 0.042, 0.062, 10, v * 0.8, o);                          // ear
			s.Tube(0.445, 0.33, 0.47, 0.24, 0.455, 0.16, 0.018, 0.009, v, o);          // trunk
			s.Tube(0.435, 0.29, 0.46, 0.265, 0.482, 0.28, 0.006, 0.003, v, 0.004);     // tusk
			s.Tube(0.34, 0.25, 0.342, 0.17, 0.345, 0.09, 0.032, 0.03, v, o);           // near legs
			s.Tube(0.21, 0.25, 0.21, 0.17, 0.21, 0.09, 0.034, 0.032, v, o);
			s.Ell(0.418, 0.356, 0.005, 0.005, 0, 0.0);                                  // eye
			s.End();
		}

		void Giraffe(Scene& s, double v)
		{
			s.Begin();
			const double o = 0.005, far = v * 0.78;
			s.Tube(0.79, 0.36, 0.79, 0.26, 0.79, 0.16, 0.008, 0.007, far, o);          // far legs
			s.Tube(0.86, 0.36, 0.865, 0.26, 0.87, 0.16, 0.008, 0.007, far, o);
			s.Tube(0.88, 0.38, 0.89, 0.34, 0.895, 0.30, 0.003, 0.002, v);               // tail
			s.Ell(0.825, 0.38, 0.06, 0.035, -10, v, o);                                 // body
			s.Tube(0.78, 0.39, 0.755, 0.50, 0.745, 0.62, 0.016, 0.009, v, o);          // neck
			s.Ell(0.73, 0.632, 0.025, 0.011, -15, v, o);                                // head
			s.Line(0.742, 0.638, 0.744, 0.658, 0.003, 0.003, v);                        // ossicones
			s.Line(0.75, 0.636, 0.753, 0.655, 0.003, 0.003, v);
			s.Tube(0.78, 0.355, 0.775, 0.26, 0.772, 0.16, 0.009, 0.008, v, o);         // near legs
			s.Tube(0.855, 0.355, 0.857, 0.26, 0.86, 0.16, 0.009, 0.008, v, o);
			const double Spots[8][2] = { { 0.80, 0.385 }, { 0.83, 0.37 }, { 0.855, 0.39 }, { 0.815, 0.40 }, { 0.77, 0.43 }, { 0.762, 0.48 }, { 0.756, 0.53 }, { 0.75, 0.58 } };
			for (const auto& p : Spots) { s.Ell(p[0], p[1], 0.007, 0.006, 20, v * 0.55); }
			s.End();
		}

		// --- scenes --------------------------------------------------------------------------------------------------

		void WildWorld(Scene& s)
		{
			const double Stars[7][2] = { { 0.08, 0.95 }, { 0.22, 0.96 }, { 0.40, 0.93 }, { 0.62, 0.95 }, { 0.36, 0.80 }, { 0.58, 0.82 }, { 0.20, 0.72 } };
			for (const auto& p : Stars) { s.Ell(p[0], p[1], 0.004, 0.004, 0, 0.6); }
			s.Ell(0.12, 0.86, 0.045, 0.045, 0, 0.55);                                    // crescent moon
			s.Ell(0.135, 0.875, 0.04, 0.04, 0, 0.0);
			s.Poly({ 0, 0.10, 0, 0.30, 0.10, 0.34, 0.22, 0.30, 0.35, 0.36, 0.50, 0.31, 0.60, 0.34, 1.0, 0.28, 1.0, 0.10 }, 0.16); // far hills
			s.Poly({ 0.52, 0.20, 0.665, 0.60, 0.735, 0.60, 0.92, 0.20 }, 0.32);          // volcano
			s.Ell(0.70, 0.60, 0.035, 0.012, 0, 0.75);                                    // glowing crater
			s.Tube(0.69, 0.59, 0.67, 0.50, 0.64, 0.38, 0.006, 0.003, 0.7);               // lava
			s.Tube(0.715, 0.59, 0.73, 0.50, 0.76, 0.40, 0.005, 0.002, 0.6);
			s.Ell(0.71, 0.665, 0.045, 0.03, 0, 0.26);                                    // smoke
			s.Ell(0.745, 0.735, 0.055, 0.035, 0, 0.24);
			s.Ell(0.80, 0.81, 0.065, 0.04, 0, 0.22);
			s.Ell(0.87, 0.865, 0.06, 0.035, 0, 0.2);
			s.Poly({ 0, 0, 0, 0.17, 0.25, 0.19, 0.5, 0.18, 0.75, 0.2, 1, 0.18, 1, 0 }, 0.12); // ground
			Palm(s, 0.95, 0.18, 0.94, 0.50, 0.45);
			Sauropod(s, 0.72);
			Pterosaur(s, 0.30, 0.86, 1.0, 0.78);
			Pterosaur(s, 0.53, 0.90, 0.7, 0.6);
			TRex(s, 1.0);
			Triceratops(s, 0.95);
			Palm(s, 0.055, 0.0, 0.07, 0.40, 0.6);
			const double Ferns[5][4] = { { 0.80, 0.12, 0.82, 0.10 }, { 0.84, 0.15, 0.84, 0.11 }, { 0.88, 0.15, 0.88, 0.11 }, { 0.92, 0.12, 0.90, 0.10 }, { 0.95, 0.08, 0.92, 0.07 } };
			for (const auto& f : Ferns) { s.Tube(0.86, 0.04, f[2], f[3], f[0], f[1], 0.008, 0.002, 0.6); }
		}

		void TRexAlone(Scene& s)
		{
			s.Poly({ 0, 0, 0, 0.12, 0.3, 0.13, 0.7, 0.12, 1, 0.13, 1, 0 }, 0.12);       // ground
			s.Cx = 0.69; s.Cy = 0.31; s.S = 1.75; s.Ox = 0.5; s.Oy = 0.47;
			TRex(s, 1.0);
		}

		void Savanna(Scene& s)
		{
			s.Ell(0.80, 0.80, 0.07, 0.07, 0, 0.5);                                       // sun
			const double Birds[3][2] = { { 0.30, 0.85 }, { 0.36, 0.88 }, { 0.42, 0.84 } };
			for (const auto& b : Birds)
			{
				s.Tube(b[0] - 0.02, b[1] + 0.008, b[0] - 0.01, b[1] + 0.006, b[0], b[1], 0.003, 0.003, 0.6);
				s.Tube(b[0], b[1], b[0] + 0.01, b[1] + 0.006, b[0] + 0.02, b[1] + 0.008, 0.003, 0.003, 0.6);
			}
			s.Poly({ 0, 0.10, 0, 0.24, 0.15, 0.27, 0.35, 0.23, 0.55, 0.28, 0.75, 0.24, 1, 0.27, 1, 0.10 }, 0.15); // far hills
			s.Poly({ 0, 0, 0, 0.16, 0.4, 0.17, 0.7, 0.16, 1, 0.17, 1, 0 }, 0.12);       // ground
			s.Tube(0.60, 0.16, 0.59, 0.35, 0.62, 0.48, 0.012, 0.008, 0.55);              // acacia
			s.Tube(0.615, 0.45, 0.58, 0.52, 0.55, 0.56, 0.006, 0.004, 0.55);
			s.Tube(0.62, 0.46, 0.66, 0.52, 0.70, 0.55, 0.006, 0.004, 0.55);
			s.Ell(0.62, 0.59, 0.16, 0.035, 0, 0.55);
			s.Ell(0.56, 0.605, 0.08, 0.025, 0, 0.55);
			s.Ell(0.69, 0.605, 0.08, 0.025, 0, 0.55);
			Giraffe(s, 0.85);
			Elephant(s, 1.0);
			const double Grass[6] = { 0.05, 0.48, 0.55, 0.66, 0.92, 0.97 };
			for (double gx : Grass)
			{
				s.Line(gx, 0.03, gx - 0.012, 0.075, 0.004, 0.001, 0.5);
				s.Line(gx, 0.03, gx + 0.002, 0.085, 0.004, 0.001, 0.5);
				s.Line(gx, 0.03, gx + 0.014, 0.07, 0.004, 0.001, 0.5);
			}
		}

		// --- rasteriser ----------------------------------------------------------------------------------------------

		struct TubeSampled
		{
			double X[25], Y[25], R[25];
		};

		bool InsideEllipse(const double* A, double grow, double x, double y)
		{
			const double dx = x - A[0], dy = y - A[1];
			const double c = std::cos(A[4]), s = std::sin(A[4]);
			const double u = (dx * c + dy * s) / (A[2] + grow), v = (-dx * s + dy * c) / (A[3] + grow);
			return u * u + v * v <= 1.0;
		}

		bool InsideTube(const TubeSampled& T, double grow, double x, double y)
		{
			for (int k = 0; k < 24; ++k)
			{
				const double ax = T.X[k], ay = T.Y[k], bx = T.X[k + 1] - ax, by = T.Y[k + 1] - ay;
				const double L2 = bx * bx + by * by;
				double t = L2 > 0 ? ((x - ax) * bx + (y - ay) * by) / L2 : 0.0;
				t = std::clamp(t, 0.0, 1.0);
				const double px = ax + t * bx - x, py = ay + t * by - y;
				const double r = T.R[k] + t * (T.R[k + 1] - T.R[k]) + grow;
				if (px * px + py * py <= r * r) { return true; }
			}
			return false;
		}

		bool InsidePoly(const std::vector<double>& P, double x, double y)
		{
			bool bIn = false;
			const size_t n = P.size() / 2;
			for (size_t i = 0, j = n - 1; i < n; j = i++)
			{
				const double xi = P[2 * i], yi = P[2 * i + 1], xj = P[2 * j], yj = P[2 * j + 1];
				if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) { bIn = !bIn; }
			}
			return bIn;
		}

		void Paint(const Prim& p, double grow, double value, int N, int SS, std::vector<double>& Img)
		{
			double x0, x1, y0, y1;
			TubeSampled T{};
			if (p.Kind == EKind::Ellipse)
			{
				const double r = std::max(p.A[2], p.A[3]) + grow;
				x0 = p.A[0] - r; x1 = p.A[0] + r; y0 = p.A[1] - r; y1 = p.A[1] + r;
			}
			else if (p.Kind == EKind::Tube)
			{
				for (int k = 0; k <= 24; ++k)
				{
					const double t = k / 24.0, a = (1 - t) * (1 - t), b = 2 * (1 - t) * t, c = t * t;
					T.X[k] = a * p.A[0] + b * p.A[2] + c * p.A[4];
					T.Y[k] = a * p.A[1] + b * p.A[3] + c * p.A[5];
					T.R[k] = p.A[6] + t * (p.A[7] - p.A[6]);
				}
				const double r = std::max(p.A[6], p.A[7]) + grow;
				x0 = std::min({ p.A[0], p.A[2], p.A[4] }) - r; x1 = std::max({ p.A[0], p.A[2], p.A[4] }) + r;
				y0 = std::min({ p.A[1], p.A[3], p.A[5] }) - r; y1 = std::max({ p.A[1], p.A[3], p.A[5] }) + r;
			}
			else
			{
				x0 = y0 = 1e9; x1 = y1 = -1e9;
				for (size_t i = 0; i + 1 < p.Pts.size(); i += 2)
				{
					x0 = std::min(x0, p.Pts[i]); x1 = std::max(x1, p.Pts[i]);
					y0 = std::min(y0, p.Pts[i + 1]); y1 = std::max(y1, p.Pts[i + 1]);
				}
			}
			const int X0 = std::max(0, static_cast<int>(std::floor(x0 * N))), X1 = std::min(N - 1, static_cast<int>(std::ceil(x1 * N)));
			const int Y0 = std::max(0, static_cast<int>(std::floor(y0 * N))), Y1 = std::min(N - 1, static_cast<int>(std::ceil(y1 * N)));
			for (int Y = Y0; Y <= Y1; ++Y)
			{
				for (int X = X0; X <= X1; ++X)
				{
					int Hits = 0;
					for (int j = 0; j < SS; ++j)
					{
						for (int i = 0; i < SS; ++i)
						{
							const double x = (X + (i + 0.5) / SS) / N, y = (Y + (j + 0.5) / SS) / N;
							const bool bIn = p.Kind == EKind::Ellipse ? InsideEllipse(p.A, grow, x, y) : p.Kind == EKind::Tube ? InsideTube(T, grow, x, y) : InsidePoly(p.Pts, x, y);
							Hits += bIn ? 1 : 0;
						}
					}
					if (Hits == 0) { continue; }
					const double c = static_cast<double>(Hits) / (SS * SS);
					double& Px = Img[static_cast<size_t>(Y) * static_cast<size_t>(N) + static_cast<size_t>(X)];
					Px = Px * (1.0 - c) + value * c;
				}
			}
		}
	}

	const std::vector<SceneTargetInfo>& SceneTargets()
	{
		static const std::vector<SceneTargetInfo> Targets = {
			{ "wild_world", "Wild world (dinosaurs)", "A prehistoric wilderness: long-necked sauropod, T. rex, triceratops, pterosaurs, a smoking volcano, palms, ferns and a crescent moon." },
			{ "t_rex", "T. rex", "A single large Tyrannosaurus in profile." },
			{ "savanna", "Wild animals (savanna)", "An elephant and a giraffe beside an acacia tree, with birds and the sun." },
		};
		return Targets;
	}

	bool RenderSceneTarget(const std::string& Id, int N, std::vector<double>& Out)
	{
		using namespace scene_detail;
		if (N < 16) { return false; }
		Scene s;
		if (Id == "wild_world") { WildWorld(s); }
		else if (Id == "t_rex") { TRexAlone(s); }
		else if (Id == "savanna") { Savanna(s); }
		else { return false; }
		std::vector<double> Img(static_cast<size_t>(N) * static_cast<size_t>(N), 0.0);
		const int SS = N <= 512 ? 3 : 2;
		for (size_t i = 0; i < s.P.size();)
		{
			size_t j = i + 1; // run of prims of one animal (or a single scenery prim)
			while (s.P[i].Group != 0 && j < s.P.size() && s.P[j].Group == s.P[i].Group) { ++j; }
			for (size_t k = i; k < j; ++k)
			{
				if (s.P[k].Outline > 0.0 && s.P[k].Kind != EKind::Poly) { Paint(s.P[k], s.P[k].Outline, 0.0, N, SS, Img); }
			}
			for (size_t k = i; k < j; ++k) { Paint(s.P[k], 0.0, s.P[k].V, N, SS, Img); }
			i = j;
		}
		for (double& v : Img) { v = std::clamp(v, 0.0, 1.0); }
		Out = std::move(Img);
		return true;
	}
}
