#pragma once
#include "Market.h"
#include <string_view>

namespace ECO::Rivals
{
	using Hour = std::uint32_t;
	enum class Share : std::uint8_t { Independent, Partner, Owner };
	enum class Policy : std::uint8_t { Steady, Network, Speculate };
	struct Firm { Category goods; int price; int weekly; };
	// Matches the two landmarks per city in Sites::markets. Stable save order.
	inline constexpr std::array<Firm,10> firms{{
		{Category::Misc,10000,500},{Category::Food,8000,400},
		{Category::Potions,12000,600},{Category::Misc,9000,450},
		{Category::Misc,10000,500},{Category::Food,8000,400},
		{Category::Misc,11000,550},{Category::Clothing,12000,600},
		{Category::Misc,10000,500},{Category::Food,9000,450}
	}};
	constexpr Hold City(unsigned i) { return static_cast<Hold>(i/2); }
	inline constexpr unsigned none = 10;
	inline constexpr int goal = 3000, cap = 6000, vault = 50000;
	inline constexpr Hour week = 168, duration = 2*week;
	struct Branch {
		Share share{};
		Policy policy{};
		Hour due{}, lockedUntil{};
		int balance{}, last{};
		std::uint32_t weeks{};
		constexpr bool Valid() const
		{
			if (lockedUntil>due || (share!=Share::Owner && lockedUntil) || share > Share::Owner || policy > Policy::Speculate || balance<0 || balance>vault ||
				last<0 || last>2000 || (share!=Share::Owner && policy!=Policy::Steady)) return false;
			return share==Share::Independent ? !due && !balance && !last && !weeks : due>0;
		}
		constexpr bool Manage(Policy choice, Hour now)
		{
			if (choice>Policy::Speculate || choice==policy || share!=Share::Owner || now<lockedUntil || now>=due) return false;
			policy=choice;
			lockedUntil=due;
			return true;
		}
		constexpr int Payout(unsigned i, int prosperity, bool featured, int rate, unsigned roll) const
		{
			if (i>=firms.size() || share==Share::Independent) return 0;
			int amount= firms[i].weekly * (100 + std::clamp(prosperity,0,25) + (featured?20:0))/100;
			if (share==Share::Partner) return amount/4;
			if (policy==Policy::Network) return amount/2;
			if (policy==Policy::Speculate)
				return roll%4==0 ? 0 : amount * std::clamp(rate,7500,12500)/10000 * 17/10;
			return amount;
		}
		constexpr bool Credit(Hour now, int amount)
		{
			if (!due || now<due || amount<0 || amount>2000 || share==Share::Independent) return false;
			// A capped catch-up skips older periods rather than replaying them every hour.
			due += ((now-due)/week+1)*week;
			last=std::min(amount,vault-balance);
			balance+=last;
			++weeks;
			return true;
		}
		constexpr int Collect() { int result=balance; balance=0; return result; }
	};
	// Independent firms recover gradually. A week of receivership is a
	// local business event only and never modifies a vanilla merchant.
	struct Competition {
		int pressure{};
		Hour until{};
		constexpr bool Distressed(Hour hour) const { return hour<until; }
		constexpr bool Valid() const { return pressure>=0 && pressure<3000 && (!until || !pressure); }
		constexpr void Midnight(Hour now)
		{
			if (until && now>=until) until=0;
			pressure=std::max(0,pressure-100);
		}
		constexpr bool Compete(Hour now,int gold)
		{
			if (Distressed(now) || gold<=0) return false;
			until=0;
			pressure+=std::min(gold,3000);
			if (pressure<3000) return false;
			pressure=0;
			until=now+week;
			return true;
		}
	};
	struct Book {
		std::array<Branch, firms.size()> branches{};
		std::array<Competition,firms.size()> competition{};
		constexpr int DistressedCount(Hold city,Hour hour) const
		{
			int count=0;
			for (unsigned i=0;i<none;++i)
				if (City(i)==city && branches[i].share==Share::Independent && competition[i].Distressed(hour)) ++count;
			return count;
		}
		unsigned target{none};
		Hour deadline{};
		int points{};
		constexpr bool Valid() const
		{
			for (const auto& b:branches) if (!b.Valid()) return false;
			for (const auto& c:competition) if (!c.Valid()) return false;
			if (target==none) return !points && !deadline;
			return target<none && deadline && points>=0 && points<=cap && branches[target].share==Share::Independent;
		}
		constexpr void Clear() { target=none; deadline=0; points=0; }
		constexpr bool Expire(Hour now)
		{
			if (target==none || now<deadline) return false;
			Clear();
			return true;
		}
		constexpr bool Start(unsigned i, Hour now)
		{
			if (target!=none || i>=none || branches[i].share!=Share::Independent) return false;
			target=i; points=0; deadline=now+duration; return true;
		}
		constexpr bool Sale(Hour now, Hold hold, Category goods, int gold)
		{
			if (target>=none || now>=deadline || gold<=0) return false;
			const bool ready=points>=goal;
			const int multiplier=1+(hold==City(target))+(goods==firms[target].goods);
			points=std::min(cap,points+std::min(cap,gold)*multiplier);
			return !ready && points>=goal;
		}
		constexpr int Quote(unsigned i, Share offer, Hour now) const
		{
			if (i>=none || offer==Share::Independent || offer>Share::Owner) return 0;
			const auto& b=branches[i];
			if (b.share>=offer) return 0;
			if (b.share==Share::Partner) return firms[i].price*7/10;
			if (target!=i || points<goal || now>=deadline) return 0;
			const int discount=(points-goal)*20/(cap-goal)+(competition[i].Distressed(now)?10:0);
			return firms[i].price*(offer==Share::Partner?30:100)*(100-discount)/10000;
		}
		constexpr bool Sign(unsigned i, Share offer, Hour now, int price)
		{
			if (price<=0 || price!=Quote(i,offer,now)) return false;
			auto& b=branches[i];
			b.share=offer;
			competition[i]={};
			if (!b.due) b.due=now+week;
			if (target==i) Clear();
			return true;
		}
		constexpr int DemandBonus(Hold city) const
		{
			int bonus=0;
			for (unsigned i=0;i<none;++i) {
				const auto& b=branches[i];
				if (City(i)==city && b.share==Share::Owner) bonus+=b.policy==Policy::Network?20:5;
			}
			return bonus;
		}
	};
}
