#include "app_entry.h"
#include "audio_config.h"
#include "linker.h"

#include "ics52000.h"
#include "console.h"
#include "dsp.h"
#include "types.h"
#include <stdio.h>

#include "clock.h"

global float32_t       BeamSpectrum[DSP_BUFFER_LEN] DTCM;
global AudioFrameView  View     DTCM;
global PrevAudioFrame  Prev     DTCM;
global FFT_Spectrum    Spec     RAM1; // slight penalty (~0.10ms) for placing
global SRP_State       State    RAM1; // these two in RAM1 instead of DTCM
global SRP_PHAT        Srp      DTCM;
global Logmel          Mel      DTCM;

global const MicArray MicPositions = { {
    { 0.078513f, -0.108064f, 0.0f }, // mic 0: lower left
    { -0.078513f, -0.108064f, 0.0f }, // mic 1: lower right
    {  0.127037f,  0.041277f, 0.0f }, // mic 2: right
    {  0.000000f,  0.133575f, 0.0f }, // mic 3: top
    // { -0.127037f,  0.041277f, 0.0f }, // mic 4: left
} };
global const SRP_Grid Grid = {
    .az_start = -45.0f, .az_step = 1.0f,
    .el_start = -45.0f, .el_step = 1.0f
};

void app_main(void)
{
    ics52000_init();
    dsp_init_spectrum();
    dsp_init_srp(&Grid, &MicPositions, &State);
    console_init();
	BENCHMARK_INIT("DSP");

    uint32_t last_seq = 0;
	View.mode = MIC_MODE_ACTIVE;
	while (true)
	{
		if (!ics52000_read(&View) || View.seq == last_seq) continue;

		for (uint32_t i = 0; i < 100; i++)
		{
			BENCHMARK_BEGIN();
			dsp_compute_spectrum(View.frame, &Prev, &Spec, MIC_COUNT);
			dsp_compute_srp(&State, &Spec, &Srp);
			dsp_beamform_delay_sum(&Spec, &MicPositions, Srp.azimuth, Srp.elevation, BeamSpectrum);
			const float32_t* active_mel_input = BeamSpectrum;
			dsp_compute_logmel_frame(Spec.scratch, active_mel_input, View.mode, &Mel);
			BENCHMARK_END();
		}
		BENCHMARK_REPORT();
	}
}
