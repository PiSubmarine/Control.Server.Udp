#include "PiSubmarine/Control/Server/Udp/Server.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "PiSubmarine/Error/Api/MakeError.h"

namespace PiSubmarine::Control::Server::Udp
{
    namespace
    {
        constexpr std::size_t EncodedFieldSize = sizeof(std::uint32_t);

        [[nodiscard]] Error::Api::Error MakeContractError()
        {
            return Error::Api::MakeError(Error::Api::ErrorCondition::ContractError);
        }

        [[nodiscard]] std::uint32_t ReadUInt32BigEndian(std::span<const std::byte> bytes, std::size_t offset)
        {
            return (static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[offset])) << 24U)
                | (static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[offset + 1])) << 16U)
                | (static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[offset + 2])) << 8U)
                | static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[offset + 3]));
        }

        [[nodiscard]] std::vector<std::byte> EncodeString(const std::string& value)
        {
            std::vector<std::byte> bytes;
            bytes.reserve(value.size());
            for (const char character : value)
            {
                bytes.push_back(static_cast<std::byte>(character));
            }

            return bytes;
        }

        [[nodiscard]] Security::Aead::Api::Key MakeKey(const Lease::Api::LeaseSecret& leaseSecret)
        {
            return Security::Aead::Api::Key{.Value = leaseSecret.Value};
        }

        [[nodiscard]] Security::Aead::Api::AssociatedData MakeAssociatedData(const Lease::Api::LeaseId& leaseId)
        {
            return Security::Aead::Api::AssociatedData{.Value = EncodeString(leaseId.Value)};
        }

        struct Packet
        {
            Lease::Api::LeaseId LeaseId;
            Security::Nonce::Api::Nonce Nonce;
            Security::Aead::Api::Ciphertext Ciphertext;
        };

        [[nodiscard]] Error::Api::Result<Packet> ParsePacket(std::span<const std::byte> bytes)
        {
            if (bytes.size() < EncodedFieldSize * 2)
            {
                return std::unexpected(MakeContractError());
            }

            std::size_t offset = 0;
            const auto leaseIdLength = ReadUInt32BigEndian(bytes, offset);
            offset += EncodedFieldSize;
            if (bytes.size() - offset < leaseIdLength + EncodedFieldSize)
            {
                return std::unexpected(MakeContractError());
            }

            Lease::Api::LeaseId leaseId;
            leaseId.Value.reserve(leaseIdLength);
            for (std::uint32_t index = 0; index < leaseIdLength; ++index)
            {
                leaseId.Value.push_back(static_cast<char>(std::to_integer<unsigned char>(bytes[offset + index])));
            }
            offset += leaseIdLength;

            const auto nonceLength = ReadUInt32BigEndian(bytes, offset);
            offset += EncodedFieldSize;
            if (bytes.size() - offset < nonceLength)
            {
                return std::unexpected(MakeContractError());
            }

            Security::Nonce::Api::Nonce nonce;
            nonce.Value.assign(
                bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                bytes.begin() + static_cast<std::ptrdiff_t>(offset + nonceLength));
            offset += nonceLength;

            Security::Aead::Api::Ciphertext ciphertext;
            ciphertext.Value.assign(
                bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                bytes.end());

            return Packet{
                .LeaseId = std::move(leaseId),
                .Nonce = std::move(nonce),
                .Ciphertext = std::move(ciphertext)};
        }
    }

    Server::Server(
        Api::Input::ISink& sink,
        const ::PiSubmarine::Control::IDeserializer& deserializer,
        const Lease::Api::ILeaseSecretProvider& leaseSecretProvider,
        const ::PiSubmarine::Security::Aead::Api::IProvider& aeadProvider,
        ::PiSubmarine::Udp::Api::IReceiver& receiver)
        : m_Sink(sink)
        , m_Deserializer(deserializer)
        , m_LeaseSecretProvider(leaseSecretProvider)
        , m_AeadProvider(aeadProvider)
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

            const auto packetResult = ParsePacket(receiveResult->value().Payload);
            if (!packetResult.has_value() || packetResult->LeaseId.Value.empty())
            {
                continue;
            }

            const auto secretResult = m_LeaseSecretProvider.GetLeaseSecret(packetResult->LeaseId);
            if (!secretResult.has_value())
            {
                continue;
            }

            const auto plaintextResult = m_AeadProvider.Open(
                MakeKey(*secretResult),
                packetResult->Nonce,
                packetResult->Ciphertext,
                MakeAssociatedData(packetResult->LeaseId));
            if (!plaintextResult.has_value())
            {
                continue;
            }

            const auto deserializeResult = m_Deserializer.Deserialize(plaintextResult->Value);
            if (!deserializeResult.has_value())
            {
                continue;
            }

            if (deserializeResult->LeaseId != packetResult->LeaseId)
            {
                continue;
            }

            const auto submitResult = m_Sink.Submit(*deserializeResult);
            static_cast<void>(submitResult);
        }
    }
}
