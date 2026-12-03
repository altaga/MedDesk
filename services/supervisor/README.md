# supervisor

Starts the services in `config/system.example.conf`, restarts any that exit, and kills those that send no
heartbeat for 2 s. Stale data is marked by each adapter. Status: implemented.
