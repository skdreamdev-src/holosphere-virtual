#include "Science/HoloField.h"

namespace holo::wave
{
	ValidationReport ValidateGrid(const GridSpec& Grid)
	{
		ValidationReport R;
		if (Grid.Nx < 1 || Grid.Ny < 1 || Grid.Nx > kMaxSamplesPerAxis || Grid.Ny > kMaxSamplesPerAxis)
		{
			R.Error("wave.grid.invalid_size", Format("Grid size %d x %d is outside the supported range 1..%d samples per axis; "
				"choose a sample count within the range.", Grid.Nx, Grid.Ny, kMaxSamplesPerAxis));
		}
		if (!std::isfinite(Grid.DxM) || !std::isfinite(Grid.DyM) || !(Grid.DxM > 0.0) || !(Grid.DyM > 0.0))
		{
			R.Error("wave.grid.invalid_pitch", Format("Sample pitch (dx = %g m, dy = %g m) must be finite and positive.", Grid.DxM, Grid.DyM));
		}
		return R;
	}

	ValidationReport ValidateField(const Field2D& Field)
	{
		ValidationReport R = ValidateGrid(Field.Grid);
		if (!std::isfinite(Field.WavelengthM) || !(Field.WavelengthM > 0.0))
		{
			R.Error("wave.field.invalid_wavelength", Format("Wavelength %g m must be finite and positive.", Field.WavelengthM));
		}
		if (!std::isfinite(Field.PlaneZM))
		{
			R.Error("wave.field.invalid_plane", "Plane position PlaneZM must be finite.");
		}
		if (R.HasErrors()) { return R; }
		if (Field.Data.size() != Field.Grid.Count())
		{
			R.Error("wave.field.size_mismatch", Format("Field holds %llu samples but the grid %d x %d needs %llu.",
				static_cast<unsigned long long>(Field.Data.size()), Field.Grid.Nx, Field.Grid.Ny,
				static_cast<unsigned long long>(Field.Grid.Count())));
			return R;
		}
		size_t Bad = 0;
		bool bAnyPower = false;
		for (const Complex& V : Field.Data)
		{
			if (!IsFinite(V)) { ++Bad; }
			else if (V.real() != 0.0 || V.imag() != 0.0) { bAnyPower = true; }
		}
		if (Bad > 0)
		{
			R.Error("wave.field.non_finite", Format("Field contains %llu non-finite (NaN/Inf) samples; fix the source or element "
				"that produced them.", static_cast<unsigned long long>(Bad)));
		}
		else if (!bAnyPower)
		{
			R.Warn("wave.field.zero_power", "Field is identically zero; outputs will be zero and relative metrics are undefined.");
		}
		return R;
	}

	ValidationReport CreateField(const GridSpec& Grid, double WavelengthM, double PlaneZM, Field2D& OutField, uint64_t MaxBytes)
	{
		OutField = Field2D();
		ValidationReport R = ValidateGrid(Grid);
		if (!std::isfinite(WavelengthM) || !(WavelengthM > 0.0))
		{
			R.Error("wave.field.invalid_wavelength", Format("Wavelength %g m must be finite and positive.", WavelengthM));
		}
		if (!std::isfinite(PlaneZM)) { R.Error("wave.field.invalid_plane", "Plane position must be finite."); }
		if (R.HasErrors()) { return R; }
		const uint64_t Bytes = static_cast<uint64_t>(Grid.Count()) * sizeof(Complex);
		if (Bytes > MaxBytes)
		{
			R.Error("wave.resource.memory_limit", Format("Field of %d x %d samples needs %.1f MiB, above the limit of %.1f MiB; "
				"reduce the grid or raise the limit explicitly.", Grid.Nx, Grid.Ny, static_cast<double>(Bytes) / 1048576.0,
				static_cast<double>(MaxBytes) / 1048576.0));
			return R;
		}
		OutField.Grid = Grid;
		OutField.WavelengthM = WavelengthM;
		OutField.PlaneZM = PlaneZM;
		OutField.Data.assign(Grid.Count(), Complex(0.0, 0.0));
		return R;
	}
}
