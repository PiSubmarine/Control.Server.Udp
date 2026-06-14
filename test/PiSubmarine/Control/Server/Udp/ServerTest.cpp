#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "PiSubmarine/Control/Api/Input/ISinkMock.h"
#include "PiSubmarine/Control/IDeserializerMock.h"
#include "PiSubmarine/Control/Server/Udp/Server.h"
#include "PiSubmarine/Error/Api/MakeError.h"
#include "PiSubmarine/Lease/Api/ILeaseSecretProviderMock.h"
#include "PiSubmarine/Security/Api/Nonce.h"
#include "PiSubmarine/Security/Aead/Api/IProviderMock.h"
#include "PiSubmarine/Udp/Api/IReceiverMock.h"

namespace PiSubmarine::Control::Server::Udp
{
    namespace
    {
        using ::testing::_;
        using ::testing::Return;
        using ::testing::StrictMock;

        constexpr std::size_t EncodedFieldSize = sizeof(std::uint32_t);

        void AppendUInt32BigEndian(std::vector<std::byte>& bytes, const std::uint32_t value)
        {
            bytes.push_back(static_cast<std::byte>((value >> 24U) & 0xFFU));
            bytes.push_back(static_cast<std::byte>((value >> 16U) & 0xFFU));
            bytes.push_back(static_cast<std::byte>((value >> 8U) & 0xFFU));
            bytes.push_back(static_cast<std::byte>(value & 0xFFU));
        }

        [[nodiscard]] std::vector<std::byte> EncodePacket(
            std::string_view leaseId,
            const std::vector<std::byte>& nonce,
            const std::vector<std::byte>& ciphertext)
        {
            std::vector<std::byte> bytes;
            bytes.reserve(EncodedFieldSize * 2 + leaseId.size() + nonce.size() + ciphertext.size());
            AppendUInt32BigEndian(bytes, static_cast<std::uint32_t>(leaseId.size()));
            for (const char character : leaseId)
            {
                bytes.push_back(static_cast<std::byte>(character));
            }

            AppendUInt32BigEndian(bytes, static_cast<std::uint32_t>(nonce.size()));
            bytes.insert(bytes.end(), nonce.begin(), nonce.end());
            bytes.insert(bytes.end(), ciphertext.begin(), ciphertext.end());
            return bytes;
        }

        [[nodiscard]] Lease::Api::LeaseSecret MakeLeaseSecret()
        {
            return Lease::Api::LeaseSecret{
                .Value = {
                    std::byte{0x00}, std::byte{0x01}, std::byte{0x02}, std::byte{0x03},
                    std::byte{0x04}, std::byte{0x05}, std::byte{0x06}, std::byte{0x07},
                    std::byte{0x08}, std::byte{0x09}, std::byte{0x0A}, std::byte{0x0B},
                    std::byte{0x0C}, std::byte{0x0D}, std::byte{0x0E}, std::byte{0x0F},
                    std::byte{0x10}, std::byte{0x11}, std::byte{0x12}, std::byte{0x13},
                    std::byte{0x14}, std::byte{0x15}, std::byte{0x16}, std::byte{0x17},
                    std::byte{0x18}, std::byte{0x19}, std::byte{0x1A}, std::byte{0x1B},
                    std::byte{0x1C}, std::byte{0x1D}, std::byte{0x1E}, std::byte{0x1F}}};
        }

        [[nodiscard]] Security::Aead::Api::Key MakeKey()
        {
            return Security::Aead::Api::Key{.Value = MakeLeaseSecret().Value};
        }

        [[nodiscard]] Security::Aead::Api::AssociatedData MakeAssociatedData()
        {
            return Security::Aead::Api::AssociatedData{
                .Value = {
                    std::byte{'l'}, std::byte{'e'}, std::byte{'a'},
                    std::byte{'s'}, std::byte{'e'}, std::byte{'-'}, std::byte{'1'}}};
        }
    }

    TEST(ServerTest, TickSubmitsAuthenticatedDeserializedCommands)
    {
        StrictMock<Api::Input::ISinkMock> sink;
        StrictMock<::PiSubmarine::Control::IDeserializerMock> deserializer;
        StrictMock<Lease::Api::ILeaseSecretProviderMock> leaseSecretProvider;
        StrictMock<Security::Aead::Api::IProviderMock> aeadProvider;
        StrictMock<::PiSubmarine::Udp::Api::IReceiverMock> receiver;

        Server server(sink, deserializer, leaseSecretProvider, aeadProvider, receiver);

        const ::PiSubmarine::Udp::Api::Datagram datagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = EncodePacket("lease-1", {std::byte{0x10}}, {std::byte{0x20}})};
        Api::Input::OperatorCommand command{};
        command.LeaseId = Lease::Api::LeaseId{"lease-1"};

        EXPECT_CALL(receiver, TryReceive())
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(datagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(
                std::optional<::PiSubmarine::Udp::Api::Datagram>{std::nullopt})));
        EXPECT_CALL(leaseSecretProvider, GetLeaseSecret(Lease::Api::LeaseId{.Value = "lease-1"}))
            .WillOnce(Return(Error::Api::Result<Lease::Api::LeaseSecret>(MakeLeaseSecret())));
        EXPECT_CALL(aeadProvider, Open(
                        MakeKey(),
                        Security::Api::Nonce{.Value = {std::byte{0x10}}},
                        Security::Aead::Api::Ciphertext{.Value = {std::byte{0x20}}},
                        MakeAssociatedData()))
            .WillOnce(Return(Error::Api::Result<Security::Aead::Api::Plaintext>(
                Security::Aead::Api::Plaintext{.Value = {std::byte{0x01}, std::byte{0x02}}})));
        EXPECT_CALL(deserializer, Deserialize(testing::ElementsAre(std::byte{0x01}, std::byte{0x02})))
            .WillOnce(Return(Error::Api::Result<Api::Input::OperatorCommand>(command)));
        EXPECT_CALL(sink, Submit(command))
            .WillOnce(Return(Error::Api::Result<void>{}));

        server.Tick(
            std::chrono::nanoseconds(std::chrono::milliseconds(100)),
            std::chrono::nanoseconds(std::chrono::milliseconds(10)));
    }

    TEST(ServerTest, TickIgnoresDatagramsThatFailAuthentication)
    {
        StrictMock<Api::Input::ISinkMock> sink;
        StrictMock<::PiSubmarine::Control::IDeserializerMock> deserializer;
        StrictMock<Lease::Api::ILeaseSecretProviderMock> leaseSecretProvider;
        StrictMock<Security::Aead::Api::IProviderMock> aeadProvider;
        StrictMock<::PiSubmarine::Udp::Api::IReceiverMock> receiver;

        Server server(sink, deserializer, leaseSecretProvider, aeadProvider, receiver);

        const ::PiSubmarine::Udp::Api::Datagram datagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = EncodePacket("lease-1", {std::byte{0x10}}, {std::byte{0x20}})};

        EXPECT_CALL(receiver, TryReceive())
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(datagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(
                std::optional<::PiSubmarine::Udp::Api::Datagram>{std::nullopt})));
        EXPECT_CALL(leaseSecretProvider, GetLeaseSecret(_))
            .WillOnce(Return(Error::Api::Result<Lease::Api::LeaseSecret>(MakeLeaseSecret())));
        EXPECT_CALL(aeadProvider, Open(_, _, _, _))
            .WillOnce(Return(std::unexpected(Error::Api::MakeError(Error::Api::ErrorCondition::ContractError))));

        server.Tick(
            std::chrono::nanoseconds(std::chrono::milliseconds(100)),
            std::chrono::nanoseconds(std::chrono::milliseconds(10)));
    }

    TEST(ServerTest, TickIgnoresCommandsWhoseInnerLeaseIdDoesNotMatchPacketHeader)
    {
        StrictMock<Api::Input::ISinkMock> sink;
        StrictMock<::PiSubmarine::Control::IDeserializerMock> deserializer;
        StrictMock<Lease::Api::ILeaseSecretProviderMock> leaseSecretProvider;
        StrictMock<Security::Aead::Api::IProviderMock> aeadProvider;
        StrictMock<::PiSubmarine::Udp::Api::IReceiverMock> receiver;

        Server server(sink, deserializer, leaseSecretProvider, aeadProvider, receiver);

        const ::PiSubmarine::Udp::Api::Datagram datagram{
            .Peer = ::PiSubmarine::Udp::Api::Endpoint{"127.0.0.1", 9000},
            .Payload = EncodePacket("lease-1", {std::byte{0x10}}, {std::byte{0x20}})};
        Api::Input::OperatorCommand command{};
        command.LeaseId = Lease::Api::LeaseId{"lease-2"};

        EXPECT_CALL(receiver, TryReceive())
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(datagram)))
            .WillOnce(Return(Error::Api::Result<std::optional<::PiSubmarine::Udp::Api::Datagram>>(
                std::optional<::PiSubmarine::Udp::Api::Datagram>{std::nullopt})));
        EXPECT_CALL(leaseSecretProvider, GetLeaseSecret(_))
            .WillOnce(Return(Error::Api::Result<Lease::Api::LeaseSecret>(MakeLeaseSecret())));
        EXPECT_CALL(aeadProvider, Open(_, _, _, _))
            .WillOnce(Return(Error::Api::Result<Security::Aead::Api::Plaintext>(
                Security::Aead::Api::Plaintext{.Value = {std::byte{0xAA}}})));
        EXPECT_CALL(deserializer, Deserialize(testing::ElementsAre(std::byte{0xAA})))
            .WillOnce(Return(Error::Api::Result<Api::Input::OperatorCommand>(command)));

        server.Tick(
            std::chrono::nanoseconds(std::chrono::milliseconds(100)),
            std::chrono::nanoseconds(std::chrono::milliseconds(10)));
    }
}
