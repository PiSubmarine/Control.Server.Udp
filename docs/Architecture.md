# Control.Server.Udp

`PiSubmarine.Control.Server.Udp` receives operator command datagrams over UDP
and forwards valid deserialized commands into `Control.Api`.

## Responsibility

The server owns:

- reception of UDP control packets
- deserialization through `Control.Serialization.Api`
- forwarding valid commands to `Control.Api::Input::ISink`

It does not own:

- control command processing
- lease validation policy
- control state latching
- socket polling implementation

## Design

The server is a tick-driven UDP ingress adapter. On each tick it drains all
currently buffered datagrams from `Udp.Api::IReceiver`, tries to deserialize
them as `Control.Api::Input::OperatorCommand`, and forwards successfully
deserialized commands to the configured `Control.Api::Input::ISink`.

Invalid datagrams and rejected commands are ignored so the ingress path remains
robust to malformed or stale traffic. Control-side “latest command wins”
behavior is owned by the sink implementation, typically `Control.Engine`.
