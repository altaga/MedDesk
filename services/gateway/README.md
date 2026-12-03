# gateway

Serves current measurements and device health to the dashboard over HTTP and WebSocket. Measurements carry
their timestamps and quality; unavailable streams are reported as unavailable, never as stale values.
Status: not implemented. Any API route added here must follow the project's security guardrails (authentication,
authorization per object, input validation, rate limits).
