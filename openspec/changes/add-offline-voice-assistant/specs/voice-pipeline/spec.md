# Spec Delta

## Purpose

Turns microphone audio into a completed spoken turn entirely on the device: wake-word activation, end-of-utterance detection, Russian recognition and Russian synthesis, under the Raspberry Pi 5 memory and CPU budget.

## ADDED Requirements

### Requirement: Fully local audio processing

The pipeline SHALL perform wake-word detection, recognition and synthesis on the device, and MUST NOT require a network connection for any audio stage.

#### Scenario: Turn with network unavailable

- **WHEN** the device has no network route
- **THEN** a wake word followed by an utterance produces recognized text and synthesized speech
- **AND** no audio leaves the device

### Requirement: Audio capture format

The pipeline SHALL consume microphone audio as 16 kHz mono chunks of 50 ms and SHALL resample device audio when the hardware rate differs.

#### Scenario: 48 kHz microphone

- **WHEN** the capture device delivers 48 kHz audio
- **THEN** the pipeline resamples it to 16 kHz before wake-word and recognition processing
- **AND** chunk timing remains 50 ms

### Requirement: Wake-word activation

The system SHALL activate only on the fixed wake word «Гига Ёж» and its published variants, and SHALL suppress repeated activations within the configured quiet window.

#### Scenario: Wake word then command

- **WHEN** the user says «Гига Ёж, включи свет»
- **THEN** the system opens exactly one listening session
- **AND** the wake word itself is not part of the recognized request

#### Scenario: Repeated activation burst

- **WHEN** the wake word is detected several times within the quiet window
- **THEN** only the first detection opens a session

### Requirement: End-of-utterance detection

The system SHALL end a listening session from audio evidence (speech followed by silence) and SHALL close it on a no-speech timeout.

#### Scenario: Silence after request

- **WHEN** the user stops speaking for the configured silence interval
- **THEN** recognition is finalized and the turn proceeds

#### Scenario: No speech

- **WHEN** no speech is detected within the listening timeout
- **THEN** the session closes without a dialogue request
- **AND** the event is recorded in the turn log

### Requirement: Russian recognition

The system SHALL transcribe Russian speech with the bundled GigaAM v4 model and SHALL treat empty or unintelligible results as a failed turn.

#### Scenario: Clear Russian request

- **WHEN** the user speaks a Russian request
- **THEN** the recognition result is non-empty Russian text passed to routing

#### Scenario: Unintelligible audio

- **WHEN** recognition returns empty text or only noise tokens
- **THEN** the system does not call a language model
- **AND** it returns to idle

### Requirement: Russian synthesis

The system SHALL synthesize Russian replies at 24 kHz and SHALL provide at least one female and one male voice.

#### Scenario: Reply playback

- **WHEN** a dialogue reply is produced
- **THEN** the reply is synthesized and played to completion
- **AND** the voice matches the configured persona

#### Scenario: Playback cancelled

- **WHEN** a new wake word arrives during playback
- **THEN** playback stops and a new session opens

### Requirement: Session lifecycle

The system SHALL expose one session at a time with the states idle, listening, thinking and speaking, and SHALL return to idle after the reply is played or the turn fails.

#### Scenario: Normal turn

- **WHEN** a session starts
- **THEN** it passes through listening, thinking and speaking before returning to idle

#### Scenario: Follow-up window

- **WHEN** the assistant asks a clarifying question
- **THEN** the next utterance is accepted without a new wake word within the follow-up window

### Requirement: Model provenance

Every bundled speech model SHALL have a published update date within twelve months of the release date, and that date and its size SHALL be documented with the model identifier.

#### Scenario: Model review

- **WHEN** a model is added or updated
- **THEN** its identifier, size and last-update date appear in the deployment documentation
- **AND** a model older than twelve months is rejected

### Requirement: Startup validation

The system SHALL validate model files and audio devices at startup and MUST fail with an actionable message instead of starting a partial pipeline.

#### Scenario: Missing model file

- **WHEN** a configured model file is absent or unreadable
- **THEN** startup aborts
- **AND** the error names the file and the expected location

### Requirement: Resource budget

The running pipeline SHALL keep resident model memory within the documented budget for a 16 GB Raspberry Pi 5 and SHALL leave enough CPU capacity for audio capture and playback to continue without dropped chunks.

#### Scenario: Both dialogue models loaded

- **WHEN** both dialogue models are resident and a turn is running
- **THEN** audio capture continues without dropped chunks
- **AND** measured peak memory stays below the documented budget
