#pragma once
#include <cstdint>
#include <limits>
#include <string_view>

namespace ECO::CoopRules
{
	// An owner name is supplied by the STRPM relay, never by the message body.
	enum class Access { None, Owner, Buyer };
	// Never infer ownership from a nearby object, sender FormID, or matching model.
	constexpr Access StallAccess(bool ownedBase, bool remoteBase, bool ownedRecord, bool remoteRecord, bool eligible)
	{
		if (ownedBase && !remoteBase && ownedRecord && !remoteRecord) return Access::Owner;
		if (remoteBase && !ownedBase && !ownedRecord && remoteRecord && eligible) return Access::Buyer;
		return Access::None;
	}
	constexpr bool OwnerMatches(std::string_view expected, std::string_view actual)
	{
		return !expected.empty() && expected == actual;
	}
	constexpr bool AcceptSender(std::uint64_t self, std::uint64_t sender, std::string_view name)
	{
		return self != 0 && sender != 0 && self != sender && !name.empty();
	}
	constexpr bool FreshRevision(std::uint64_t incoming, std::uint64_t previous, bool sameConnection)
	{
		return incoming != 0 && (!sameConnection || incoming > previous);
	}
	constexpr std::int32_t Cost(std::int32_t count, std::int32_t price)
	{
		if (count <= 0 || price <= 0 || count > 1000) return 0;
		const auto total = static_cast<std::int64_t>(count) * price;
		return total <= std::numeric_limits<std::int32_t>::max() ? static_cast<std::int32_t>(total) : 0;
	}
	constexpr bool CanSettle(std::int32_t count, std::int32_t paid, std::int32_t available, std::int32_t price)
	{
		const auto cost = Cost(count, price);
		return cost > 0 && paid == cost && available >= count;
	}
	constexpr std::int32_t Refund(std::int32_t paid, std::int32_t count, std::int32_t received)
	{
		if (count <= 0 || received < 0 || received > count || paid <= 0 || paid % count != 0) return -1;
		return paid - (paid / count) * received;
	}
}
