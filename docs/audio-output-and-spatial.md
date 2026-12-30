# Audio output and spatial sound

Cara's DSP mixer currently delivers two-channel, 16-bit PCM. iPhone and iPad
send it through Audio Queue at the guest DSP's native sample rate; Core Audio
converts that stream to the selected output device. The Mac SDL sink also
requests two channels and lets SDL change the sample rate when needed. Both
paths retain the game's left/right separation. The current capture tap records
that same stereo signal.

The guest DSP has a `Surround` output setting and four intermediate mixer
channels, but Cara's HLE mixer currently downmixes that mode to stereo. It does
not expose a verified discrete 5.1/7.1 stream, object positions, or Dolby
Atmos metadata. A device supporting spatial playback cannot reconstruct those
missing signals from Cara's stereo output. Do not label the existing output
as native Dolby Atmos or apply a synthetic surround effect by default.

To add an honest spatial option, first verify the guest surround coefficients
against real 3DS output and preserve the four channels through the DSP mixer.
Then measure a multichannel host sink on headphones, speakers and Bluetooth,
including latency and recording parity. Keep a stereo fallback for ordinary
games and devices. This work must not change the guest DSP clock or drop
samples to maintain video speed.

The Mac SDL callback now locks the audio device while replacing its callback,
outputs silence before a game callback exists, and catches callback exceptions
before they cross SDL's C boundary. This protects startup and shutdown without
adding work to the normal filled-buffer path.
