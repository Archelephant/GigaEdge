# Spec Delta

## Purpose

Creates an auditable, timestamped record of every voice turn — what was heard, the exact prompt sent to each language model, what each model answered, and the exact text sent to synthesis — in a bounded rotating file that cannot grow without limit.

## ADDED Requirements

### Requirement: Turn correlation

Each turn SHALL have a unique turn identifier and a session identifier, and every record of that turn SHALL carry both.

#### Scenario: Correlating a turn

- **WHEN** a turn produces recognition, generation and synthesis records
- **THEN** all of them share the same turn identifier
- **AND** they appear in the order the actions occurred

### Requirement: Per-action timestamps

Every record SHALL carry a wall-clock timestamp in UTC with millisecond precision and a monotonic timestamp, both taken when the action starts.

#### Scenario: Clock adjustment

- **WHEN** the system clock is adjusted during a turn
- **THEN** monotonic timestamps still order the records correctly
- **AND** wall-clock timestamps show the adjustment

### Requirement: Recognition record

The log SHALL contain the exact text produced by recognition for the turn, including an empty result when recognition fails.

#### Scenario: Recognized request

- **WHEN** recognition returns text
- **THEN** one record contains that text unchanged
- **AND** it records the recognition duration

### Requirement: Exact model request

For every model call the log SHALL contain the exact prompt sent to the model, the model identifier, the route and the prompt token count.

#### Scenario: Prompt fidelity

- **WHEN** a turn calls a language model
- **THEN** the logged prompt is byte-identical to the prompt passed to the model
- **AND** the model identifier and prompt token count are present

### Requirement: Model response record

The log SHALL contain the exact text returned by each model and every tool call it emitted.

#### Scenario: Response with tool calls

- **WHEN** the home-control model returns text and tool calls
- **THEN** the log contains both unchanged
- **AND** each tool call records its name, arguments and result status

### Requirement: Tool policy audit

The log SHALL record the active denylist file hash and version for every tool-call decision, the accept/refuse reason, and a separate event on every policy reload with the new hash and rule counts.

#### Scenario: Tool call refused by policy

- **WHEN** a tool call is refused because the denylist matched it
- **THEN** the record contains reason `denied_by_policy`, the policy version and the file hash
- **AND** the refusal is correlateable with the same turn ID as the dialogue record

#### Scenario: Policy reloaded

- **WHEN** an administrator reloads a valid policy file
- **THEN** one `tool_policy_reload` event records the new file hash, rule counts and timestamp
- **AND** subsequent tool decisions cite that hash

### Requirement: Synthesis record

The log SHALL contain the exact text sent to synthesis together with the selected voice and the synthesis duration.

#### Scenario: Spoken reply

- **WHEN** a reply is sent to synthesis
- **THEN** the exact input text and voice are recorded
- **AND** the time to first audio and total synthesis time are recorded

### Requirement: Stage latency

The log SHALL record the duration of each stage and the end-to-end turn duration measured from wake-word activation to the end of playback.

#### Scenario: End-to-end turn

- **WHEN** a turn completes
- **THEN** one record reports wake, recognition, routing, generation, synthesis and playback durations
- **AND** the total turn duration

### Requirement: Record format

Log records SHALL be UTF-8 JSON Lines, one complete JSON object per line, with a stable schema version and documented field names.

#### Scenario: Machine-readable log

- **WHEN** an operator parses the file line by line
- **THEN** every line is valid JSON
- **AND** every record contains the schema version, timestamp, turn identifier and event type

### Requirement: Bounded rotation

The active log file SHALL rotate at 10 MB, the system SHALL keep at most five backup files, and the oldest backup SHALL be deleted when a sixth is created.

#### Scenario: Reaching the size limit

- **WHEN** the active file reaches 10 MB
- **THEN** it is rotated to a backup and a new active file is started
- **AND** no more than five backups remain
- **AND** no record is split across files

### Requirement: Logging failure isolation

A logging failure MUST NOT stop audio processing, dialogue or synthesis; the system SHALL report the failure on standard error and keep the turn running.

#### Scenario: Disk full

- **WHEN** the log cannot be written because the disk is full
- **THEN** the turn still completes
- **AND** a single warning is written to standard error

### Requirement: Privacy and secrets

The log MUST NOT contain raw audio, the Home Assistant token or other credentials by default; audio capture for debugging SHALL require an explicit opt-in.

#### Scenario: Default operation

- **WHEN** a turn is logged with default settings
- **THEN** the file contains text and timings only
- **AND** no credential value appears in it
