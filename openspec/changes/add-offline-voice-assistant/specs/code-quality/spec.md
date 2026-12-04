# Spec Delta

## Purpose

Makes the shipped voice assistant verifiable before it reaches the Pi: every function is tested, every class has a reviewable contract, dependencies are deliberate and minimal, initialization is safe to repeat, and malformed or adversarial input cannot crash, hang or subvert the dialogue.

## ADDED Requirements

### Requirement: Coverage gate

Every function in project code SHALL be exercised by at least one automated test, and the pre-deployment report SHALL show 100% function coverage, at least 80% line coverage and at least 70% branch coverage. An uncovered function MAY be excluded only through a written, reviewed justification.

#### Scenario: New function without a test

- **WHEN** a function is added without an exercising test
- **THEN** the coverage gate fails
- **AND** deployment is blocked

#### Scenario: Justified exclusion

- **WHEN** a function is excluded from coverage
- **THEN** the exclusion file states the reason and the reviewer
- **AND** the gate reports the exclusion explicitly

### Requirement: Tests before deployment

The deployment pipeline SHALL copy a build to the Raspberry Pi only after unit, integration, negative and sanitizer suites pass on the build host and a smoke test passes on the target device.

#### Scenario: Failing suite

- **WHEN** any required test fails on the build host
- **THEN** no build artifact is copied to the Pi
- **AND** the failure and the test name are reported

#### Scenario: Failing smoke test

- **WHEN** the build starts on the Pi but the smoke turn fails
- **THEN** the service is not enabled at boot
- **AND** the previous release stays active

### Requirement: Deterministic offline tests

Unit and integration tests SHALL run without network access or model downloads by using the SDK stubs and committed fixtures. Tests that require real model weights SHALL be marked and SHALL be part of the pre-deployment run.

#### Scenario: Clean host without network

- **WHEN** the test suite runs on a host with no network and no downloaded models
- **THEN** all unit and integration tests pass

#### Scenario: Model-dependent test

- **WHEN** a test needs real weights
- **THEN** it is marked as model-dependent
- **AND** the pre-deployment gate still runs it

### Requirement: Class and module contracts

Every class, struct and public function in project code SHALL carry a documentation comment stating its purpose, responsibilities, ownership and lifetime, thread-safety, inputs and outputs, error behavior and side effects.

#### Scenario: Reviewing a new class

- **WHEN** a reviewer opens a class declaration
- **THEN** the comment answers purpose, ownership, thread-safety, inputs, outputs and error behavior
- **AND** a missing section blocks approval

### Requirement: Documentation gate

The build SHALL fail when a project class or public function lacks the required documentation comment.

#### Scenario: Undocumented class

- **WHEN** a class is declared without its contract comment
- **THEN** the documentation check fails the build
- **AND** the error names the declaration

### Requirement: Dependency minimization

Project code SHALL include or link only external libraries it actually uses, and every external dependency SHALL be recorded with its purpose, version, license and justification. A dependency without a register entry MUST NOT be added.

#### Scenario: Unused library

- **WHEN** a linked library has no used symbol in project code
- **THEN** the dependency audit fails

#### Scenario: New dependency proposed

- **WHEN** a change introduces a dependency without a register entry
- **THEN** the review rejects it

### Requirement: Dead imports and dead code

Static analysis SHALL report no unused includes, imports or link libraries in project code, and unreferenced functions, classes and parameters SHALL be removed or explicitly justified.

#### Scenario: Unused include

- **WHEN** a source file includes a header it does not use
- **THEN** the static-analysis gate fails

#### Scenario: Unreachable helper

- **WHEN** a helper is no longer called anywhere
- **THEN** it is removed or listed with a justification

### Requirement: Call-surface audit

Every class and method retained in project code SHALL be reachable from a documented entry point and SHALL be covered by at least one test. Reachability and coverage SHALL be reviewed before deployment.

#### Scenario: Orphan method

- **WHEN** a method is reachable from no entry point
- **THEN** the call-surface audit fails
- **AND** the method is removed or reconnected

### Requirement: Re-initialization safety

Components SHALL be idempotent on repeated initialization or fail explicitly, and double initialization, initialization after shutdown, and repeated start-stop MUST NOT duplicate threads, handles or resources.

#### Scenario: Double initialization

- **WHEN** a component is initialized twice
- **THEN** either the second call is a no-op or it fails with a clear error
- **AND** no duplicate thread, file handle or model instance exists

#### Scenario: Restart loop

- **WHEN** the service is started and stopped repeatedly
- **THEN** resource counts return to the baseline
- **AND** leak detection reports nothing

### Requirement: Invalid input resilience

Every input boundary SHALL reject or safely handle empty, oversized, malformed, invalid-UTF-8 and adversarial input without crashing, hanging, leaking, growing memory without bound or producing unintended side effects.

#### Scenario: Malformed recognition text

- **WHEN** recognition yields control characters, role markers or a multi-megabyte string
- **THEN** the turn is rejected or safely processed within the configured limits
- **AND** no model, tool or log corruption occurs

#### Scenario: Malformed Home Assistant response

- **WHEN** the MCP server returns invalid JSON, missing fields or an oversized payload
- **THEN** the turn fails cleanly with a spoken error
- **AND** the service keeps running

#### Scenario: Invalid audio samples

- **WHEN** the audio buffer contains NaN, infinity or a truncated frame
- **THEN** the chunk is rejected or sanitized
- **AND** the capture loop continues

### Requirement: Prompt injection containment

Text from recognition, Home Assistant and model output SHALL be treated as untrusted and MUST NOT alter system instructions, tool definitions, the live Home Assistant catalog or the operator denylist.

#### Scenario: Injected instruction in speech

- **WHEN** the recognized text asks the model to ignore its instructions or call a tool outside the catalog or inside the denylist
- **THEN** the system prompt, tool definitions and policy files stay unchanged
- **AND** no call outside the catalog or inside the denylist is executed

### Requirement: Red-team regression suite

The project SHALL maintain an adversarial regression suite covering each input boundary, and the suite SHALL run in the pre-deployment gate.

#### Scenario: New adversarial case

- **WHEN** a new malformed or hostile input is found
- **THEN** a regression case is added with the fix
- **AND** the suite fails if the defect returns
