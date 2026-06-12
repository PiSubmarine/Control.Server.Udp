#include "PiSubmarine/Control/Server/Udp/Server.h"

namespace PiSubmarine::Control::Server::Udp
{
    Server::Server(
        Api::Input::ISink& sink,
        const ::PiSubmarine::Control::IDeserializer& deserializer,
        ::PiSubmarine::Udp::Api::IReceiver& receiver)
        : m_Sink(sink)
        , m_Deserializer(deserializer)
        , m_Receiver(receiver)
    {
    }

    void Server::Tick(const std::chrono::nanoseconds& uptime, const std::chrono::nanoseconds& deltaTime)
    {
        static_cast<void>(uptime);
        static_cast<void>(deltaTime);

        while (true)
        {
            const auto receiveResult = m_Receiver.TryReceive();
            if (!receiveResult.has_value())
            {
                break;
            }

            if (!receiveResult->has_value())
            {
                break;
            }

            const auto deserializeResult = m_Deserializer.Deserialize(receiveResult->value().Payload);
            if (!deserializeResult.has_value())
            {
                continue;
            }

            const auto submitResult = m_Sink.Submit(*deserializeResult);
            static_cast<void>(submitResult);
        }
    }
}
