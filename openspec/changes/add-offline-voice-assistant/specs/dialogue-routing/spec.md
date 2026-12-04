# Spec Delta

## Purpose

Decides what a recognized request means and produces one answer: home-control commands run through the GigaEdge LLM and Home Assistant tools, while other requests become an open Russian conversation with Gemma 4, with bounded failures and no silent hangs.

## ADDED Requirements

### Requirement: One route per turn

The system SHALL assign every accepted request to exactly one dialogue path — home control or open conversation — before generation starts.

#### Scenario: Home command

- **WHEN** the request asks to control or query a home device
- **THEN** the turn is routed to home control
- **AND** the chosen route is recorded in the turn log

#### Scenario: General question

- **WHEN** the request is a general question unrelated to home devices
- **THEN** the turn is routed to open conversation
- **AND** the chosen route is recorded in the turn log

### Requirement: Home control through Home Assistant

For a home-control turn the system SHALL obtain tool calls from the GigaEdge LLM and SHALL execute them against Home Assistant over MCP.

#### Scenario: Device command

- **WHEN** the user asks to turn on a light that exists in Home Assistant
- **THEN** the corresponding Home Assistant service is called
- **AND** the spoken reply reports the actual tool result

#### Scenario: Unknown device

- **WHEN** the request names a device absent from the Home Assistant catalog
- **THEN** no device service is called
- **AND** the reply states that the device was not found

### Requirement: Tool-call safety

The system SHALL execute only tool calls whose service and target entity are both present in the live Home Assistant catalog and absent from the operator-controlled denylist, and MUST refuse any other call without side effects. The denylist SHALL be stored outside the release tree, SHALL be readable by the service and writable only by an administrator, and SHALL be reloadable without restarting a voice session.

#### Scenario: Call outside the live catalog

- **WHEN** the model emits a call for a service or entity absent from the current Home Assistant catalog
- **THEN** the call is not executed
- **AND** the refusal is logged with the reason `not_in_catalog` and spoken

#### Scenario: Call blocked by the denylist

- **WHEN** the model emits a call that matches a domain, service, entity or pattern in the denylist
- **THEN** the call is not executed even if Home Assistant reports the target
- **AND** the refusal is logged with the reason `denied_by_policy` and spoken
- **AND** the active policy file hash appears in the log

#### Scenario: Policy file invalid on reload

- **WHEN** an administrator reloads a malformed denylist file
- **THEN** the previous valid policy stays active
- **AND** a warning is written to standard error and the service journal
- **AND** no tool call is executed until a valid file is reloaded

### Requirement: Open conversation

For an open-conversation turn the system SHALL generate the reply with Gemma 4 E2B and SHALL preserve dialogue history across consecutive turns.

#### Scenario: Follow-up question

- **WHEN** the user asks a follow-up that refers to the previous answer
- **THEN** the reply uses the retained history
- **AND** it remains in Russian

#### Scenario: History reset

- **WHEN** the configured idle interval expires or a reset is requested
- **THEN** the conversation history is cleared before the next turn

### Requirement: Route fallback

If the home path produces no executable tool call or fails, the system SHALL answer the same turn through open conversation instead of returning an error.

#### Scenario: Home path declines

- **WHEN** the GigaEdge LLM returns no tool call for a request
- **THEN** the request is answered by the open-conversation model
- **AND** only one reply is spoken

### Requirement: Failure handling

If both dialogue paths fail, the system SHALL speak a fixed Russian error message and return to idle without leaving the session open.

#### Scenario: Chat model unavailable

- **WHEN** the open-conversation model cannot produce a reply within the turn timeout
- **THEN** the system speaks the fixed error message
- **AND** the failure and its stage are logged

### Requirement: Degraded start without Home Assistant

When Home Assistant is unreachable at startup, the system SHALL start in chat-only mode, log the degradation and retry the connection in the background.

#### Scenario: Home Assistant offline

- **WHEN** the service starts while Home Assistant does not answer
- **THEN** voice turns still work for open conversation
- **AND** home requests receive a spoken explanation that home control is unavailable

### Requirement: Turn timeout and cancellation

Every dialogue path SHALL be bounded by a turn timeout, and a new wake word SHALL cancel in-flight generation and playback.

#### Scenario: Slow generation

- **WHEN** generation exceeds the turn timeout
- **THEN** the turn is cancelled
- **AND** the system speaks the timeout message and returns to idle

#### Scenario: Cancel before a tool call

- **WHEN** a new wake word cancels the turn before a tool call is executed
- **THEN** no Home Assistant service is called
