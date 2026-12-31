// WaterWave.inc -- function body of Height(x, y, t, iterations) -> float (unitless, zero mean).
// Shared verbatim by C++ (WaterWave.h #includes it) and the HLSL Custom nodes of MF_WaterSurface / PP_Underwater
// (Tools/Internal/WaterMaterial/build_water_assets.py pastes this file's text into the node). Keep to the C++/HLSL common
// subset: scalar floats, sin/cos/exp/sqrt/floor/ceil, for/if/break, no arrays, no vector types, no comments with
// non-ASCII characters.
//
// Based on "Very fast procedural ocean" by afl_ext (Shadertoy MdXyzX, MIT License): getwaves() + wavedx().
// Differences from the original: world position is scaled from cm into wave space (WAVE_SCALE), the result is
// centered around zero, the direction step is reduced mod 2*pi (1232.399963 mod 2*pi), the number of octaves is a
// float (the last octave fades in), and the sum is normalized by the weight of the first 12 octaves (FULL_WEIGHT)
// so that dropping octaves only removes detail and never makes the remaining waves taller.
//
// Octaves: the shape of the water (mesh vertices, C++ queries, underwater post process) uses at most 12 octaves,
// like ITERATIONS_RAYMARCH of the original. The pixel normal of the water material asks for up to 36
// (ITERATIONS_NORMAL of the original); octaves 12..35 only add ripples of a few mm on top of the same waves.
//
// Scale: the original has a height range of 1 unit for a base wavelength of 2*pi units. With OUTPUT_GAIN the range
// here is 2.26 * amplitude, so WAVE_SCALE = 1 / (2.26 * 100 cm) reproduces the original proportions at the default
// wave amplitude of 100 cm (base wavelength 2*pi * 226 cm = ~14.2 m).
//
// Inputs : x, y  world position in cm;  t  time in seconds;  iterations  number of octaves (float, 0..36)
// Result : unitless height in about -0.7..+1.0 (highest crest = 1), 90% of the time within -0.38..+0.42;
//          multiply by the wave amplitude in cm

const float WAVE_SCALE = 0.0044248f;    // wave space units per cm = 1/226 (base wavelength 2*pi*226 cm = ~14.2 m); keep in sync with WaterWave.h
const float DRAG_MULT = 0.38f;          // how much waves pull on the position of later octaves
const float ITER_ANGLE = 0.8956427928f; // 1232.399963 mod 2*pi: direction rotation per octave (radians)
const float WAVE_MEAN = 0.46577f;       // mean of exp(sin(x) - 1), centers the sum around zero
const float FULL_WEIGHT = 4.656402f;    // sum of 0.8^i for i < 12 (the octaves that shape the water)
const float OUTPUT_GAIN = 2.26f;        // scales the centered sum so that the highest crest is about 1

float n = iterations;
if (n > 36.0f) n = 36.0f;
float sumValues = 0.0f;

if (n > 0.0f) {
	float count = ceil(n);

	float px = x * WAVE_SCALE;
	float py = y * WAVE_SCALE;
	float phaseShift = sqrt(px * px + py * py) * 0.1f; // avoids every octave having the same phase everywhere

	float iter = 0.0f;
	float frequency = 1.0f;
	float timeMultiplier = 2.0f;
	float weight = 1.0f;

	for (int i = 0; i < 36; i++) {
		if (float(i) >= count) break;

		// fractional octave count: the last octave fades in as iterations grows
		float k = n - float(i);
		if (k > 1.0f) k = 1.0f;

		float dirx = sin(iter);
		float diry = cos(iter);

		float xx = (dirx * px + diry * py) * frequency + t * timeMultiplier + phaseShift;
		float wave = exp(sin(xx) - 1.0f);
		float dx = wave * cos(xx);

		float we = weight * k;
		px += dirx * (-dx) * we * DRAG_MULT;
		py += diry * (-dx) * we * DRAG_MULT;

		sumValues += (wave - WAVE_MEAN) * we;

		weight = weight * 0.8f; // mix(weight, 0.0, 0.2)
		frequency = frequency * 1.18f;
		timeMultiplier = timeMultiplier * 1.07f;
		iter += ITER_ANGLE;
	}
}

return OUTPUT_GAIN * sumValues / FULL_WEIGHT;
