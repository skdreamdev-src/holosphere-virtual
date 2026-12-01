# Service and Solver Contracts

## Solver contract
A solver receives immutable validated inputs and returns:
- Status: queued/running/completed/cancelled/failed
- Progress
- Structured diagnostics
- Versioned result snapshot
- Metrics and validation metadata

Every solver declares supported domains, precision, maximum dimensions, assumptions and known limitations.

## Required operations
- `ValidateInput(input) -> ValidationReport`
- `EstimateResources(input) -> ResourceEstimate`
- `Run(input, cancellation, progress) -> SolverResult`
- `Compare(reference, candidate) -> ErrorMetrics`
- `SerializeResult(result, destination) -> ExportReport`

## Component contract
Every component type declares:
- Stable type ID and display name
- Input/output port definitions
- Parameter schema with units and ranges
- Visual asset reference
- Solver interpretation
- Validation rules
- Optional educational description

## Error handling
No silent fallback to a different physical model. If an algorithm cannot handle an input, report why and offer a clearly labeled alternative. Record warnings in experiment history.
