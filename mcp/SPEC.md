# TigrUniversal MCP test server
Implement in Tigr, stdio JSON-RPC 2.0, newline-delimited messages. stdout protocol only; logs stderr. Negotiate supported MCP protocol version during initialize; respond with serverInfo and tools capability; handle notifications/initialized, ping, tools/list, tools/call. Validate request IDs and schemas; return JSON-RPC errors for protocol faults and isError for tool failures. No arbitrary shell execution.

Tools: universal_inspect(fixture_id), universal_run_test(test_id,host_profile), universal_run_suite(suite,host_profile), universal_compare(test_id), universal_benchmark(test_id,iterations), universal_report(run_id), universal_capabilities(). Resolve IDs from allowlisted fixture manifest; never accept arbitrary executable paths or commands. Limit iterations, wall time, memory and output; run guest in isolated worker; network disabled by default. Return structured status PASS/FAIL/SKIP, reason, metrics, artifacts and run ID. Report actual host availability.

MCP self-tests: initialize negotiation, notification no response, list schemas, valid tool call, unknown tool, invalid params, malformed JSON, concurrent IDs, timeout, oversized output, path traversal, denied network, missing fixture, unavailable host SKIP. Integration tests must invoke actual server process, not mock alone. Add CI matrix and store JSON/JUnit results.

Example configuration (after implementation):
