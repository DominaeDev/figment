#pragma once

#include "Figment.h"
#include "util/StringUtils.h"

#include <optional>
#include <vector>
#include <memory>
#include <iterator>
#include <algorithm>
#include <functional>
#include <chrono>

namespace fig
{
#if _DEBUG || _CONSOLE
	constexpr bool EnableLogging = true;
#else
	constexpr bool EnableLogging = false;
#endif

	// Debugging
	void Log(fig::string message);
	void LogLn(fig::string message = "");

	template<typename... Args>
	void Log(string fmt, Args... args)
	{
		if constexpr (EnableLogging)
		{
			Log(std::format(fmt, args));
		}
	}

	template<typename... Args>
	void LogLn(string fmt, Args... args)
	{
		if constexpr (EnableLogging)
		{
			LogLn(std::format(fmt, args));
		}
	}

	using MeasureTimeFn = std::function<void()>;
	void MeasureTime(const fig::string& label, MeasureTimeFn fn);

	fig::uuid _CreateUUID();

	fig::string Base64Encode(fig::byte_span data) noexcept;
	fig::bytes Base64Decode(fig::string_view) noexcept;

	template <typename T>
	concept UniformRandomIntegral =
		std::same_as<T, std::int16_t>
		or std::same_as<T, std::uint16_t>
		or std::same_as<T, std::int32_t>
		or std::same_as<T, std::uint32_t>
		or std::same_as<T, std::int64_t>
		or std::same_as<T, std::uint64_t>;

	template <UniformRandomIntegral T>
	T GetRandomNumber()
	{
		static std::mt19937_64 rng { std::random_device{}() };
		static std::uniform_int_distribution<T> dist;
		return dist(rng);
	}

	inline fig::timestamp now() noexcept
	{
		return fig::timestamp(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	}

	template<template <typename, typename> class Cont, typename V, typename A = std::allocator<V>>
	void container_prepend(Cont<V, A>& contA, const Cont<V, A>& contB) noexcept
	{
		contA.insert(std::begin(contA), std::begin(contB), std::end(contB));
	}

	template<template <typename, typename> class Cont, typename V, typename A = std::allocator<V>>
	void container_append(Cont<V, A>& contA, const Cont<V, A>& contB) noexcept
	{
		contA.insert(std::end(contA), std::begin(contB), std::end(contB));
	}

	template<template <typename, typename> class Cont, typename V, typename A = std::allocator<V>>
	bool erase_at(Cont<V, A>& cont, size_t index) noexcept
	{
		auto it = std::cbegin(cont);
		std::advance(it, index);
		if (it < std::cend(cont))
		{
			cont.erase(it);
			return false;
		}
		return false;
	}

	template<template <typename, typename> class Cont, typename V, typename A = std::allocator<V>>
	Cont<V, A> container_concat(const Cont<V, A>& contA, const Cont<V, A>& contB) noexcept
	{
		Cont<V, A> result;
		result.reserve(contA.size() + contB.size());
		result.insert(std::end(result), std::begin(contA), std::end(contA));
		result.insert(std::end(result), std::begin(contB), std::end(contB));
		return result;
	}

	template <typename T, typename A = std::allocator<T>>
	constexpr std::vector<T, A>::iterator flip_iterator(typename std::vector<T, A>& vec, typename std::vector<T, A>::reverse_iterator rit)
	{
		if (rit != vec.rend())
		{
			auto it = vec.begin();
			std::advance(it, (ptrdiff_t)std::distance(rit, vec.rend()) - 1);
			return it;
		}
		return vec.end();
	}

	template <typename T, typename A = std::allocator<T>>
	constexpr std::vector<T, A>::const_iterator flip_iterator(typename const std::vector<T, A>& vec, typename std::vector<T, A>::const_reverse_iterator rit)
	{
		if (rit != vec.crend())
		{
			auto it = vec.cbegin();
			std::advance(it, (ptrdiff_t)std::distance(rit, vec.crend()) - 1);
			return it;
		}
		return vec.cend();
	}

	template <std::floating_point T>
	inline constexpr int32_t ceil_int(T f)
	{
		return static_cast<int32_t>(std::ceilf(f));
	}

	template <std::floating_point T>
	inline constexpr int32_t floor_int(T f)
	{
		return static_cast<int32_t>(std::floorf(f));
	}

	template<template <typename, typename> class Cont, typename V, typename Pred, typename A = std::allocator<V>>
	inline constexpr Cont<V, A>::const_iterator find_last_if(const Cont<V, A>& cont, Pred pred)
	{
		auto itFind = std::find_if(cont.rbegin(), cont.rend(), pred);
		return flip_iterator<V>(cont, itFind);
	};

	template<template <typename, typename> class Cont, typename V, typename Pred, typename A = std::allocator<V>>
	inline Cont<V, A>::iterator find_last_if(Cont<V, A>& cont, Pred pred)
	{
		auto itFind = std::find_if(cont.rbegin(), cont.rend(), pred);
		return flip_iterator<V>(cont, itFind);
	};

	template<template <typename, typename> class Cont, typename V, typename Pred, typename A = std::allocator<V>>
	inline constexpr size_t find_index(const Cont<V, A>& cont, Pred pred)
	{
		auto it = std::find_if(cont.cbegin(), cont.cend(), pred);
		if (it != cont.cend())
			return toI(std::distance(cont.cbegin(), it));
		return fig::npos;
	};

	template <std::ranges::forward_range Range, typename Proj = std::identity, std::indirect_unary_predicate<std::projected<std::ranges::iterator_t<Range>, Proj>> Pred>
	constexpr size_t find_index_if(Range&& range, Pred pred, Proj proj = {})
	{
		auto iterator = std::ranges::find_if(range, std::move(pred), std::move(proj));
		if (iterator != std::ranges::end(range))
			return static_cast<size_t>(std::ranges::distance(std::ranges::begin(range), iterator));
		return fig::npos;
	}

	template <std::ranges::forward_range Range, typename Value, typename Proj = std::identity>
		requires std::indirect_binary_predicate<std::ranges::equal_to, std::projected<std::ranges::iterator_t<Range>, Proj>, const Value*>
	constexpr size_t find_index(Range&& range, const Value& value, Proj proj = {})
	{
		auto iterator = std::ranges::find(range, value, std::move(proj));
		if (iterator != std::ranges::end(range))
			return static_cast<size_t>(std::ranges::distance(std::ranges::begin(range), iterator));
		return fig::npos;
	}

	template<std::ranges::range R, typename T>
		requires std::same_as<std::ranges::range_value_t<R>, T>
	inline constexpr size_t index_of(const R& cont, const T& value)
	{
		auto it = std::find(cont.cbegin(), cont.cend(), value);
		if (it != cont.cend())
			return toI(std::distance(cont.cbegin(), it));
		return fig::npos;
	};

	template <std::ranges::forward_range Range, typename Value, typename Proj = std::identity>
		requires std::indirect_binary_predicate<std::ranges::equal_to, std::projected<std::ranges::iterator_t<Range>, Proj>, const Value*>
	constexpr bool erase(Range&& range, const Value& value, Proj proj = {})
	{
		if (auto it = std::ranges::remove(range, value, std::move(proj)).begin(); it != std::ranges::cend(range))
		{
			range.erase(it, std::ranges::cend(range));
			return true;
		}
		return false;
	}

	template <typename Container, typename Pred, typename Proj = std::identity>
	constexpr std::size_t erase_if(Container& container, Pred pred, Proj proj = {})
	{
		return std::erase_if(container, [&](const auto& element) {
			return std::invoke(pred, std::invoke(proj, element));
		});
	}

	template<std::ranges::range R, typename T>
		requires std::same_as<std::ranges::range_value_t<R>, T>
	inline constexpr bool erase(R& cont, const T& value)
	{
		if (auto e = std::ranges::remove(cont, value); e.begin() != e.end())
		{
			cont.erase(e.begin(), e.end());
			return true;
		}
		return false;
	}

	inline int32_t round_to_int(float value)
	{
		return static_cast<int32_t>(std::roundf(value));
	}

	template <typename T>
	inline constexpr bool is_zero(std::span<T> data) noexcept
	{
		for (T& value : data)
		{
			if (value != (T)0)
				return false;
		}
		return true;
	}

	template <typename T, size_t N>
	inline constexpr bool is_zero(std::array<T, N> arr) noexcept
	{
		for (auto& x : arr)
		{
			if (x != (T)0)
				return false;
		}
		return true;
	}

	inline bool flt_eq(float a, float b) noexcept
	{
		return std::fabs(a - b) <= std::numeric_limits<float>::epsilon() * std::max(std::fabs(a), std::fabs(b));
	}

	inline bool dbl_eq(double a, double b) noexcept
	{
		return std::abs(a - b) <= std::numeric_limits<double>::epsilon() * std::max(std::abs(a), std::abs(b));
	}

	template <typename K, typename T>
	inline std::optional<K> find_key(const std::map<K, T>& map, const T& value)
	{
		for (auto& kvp : map)
			if (kvp.second == value)
				return kvp.first;
		return std::nullopt;
	}

	template <typename K, typename T> 
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline fig::string constexpr enum_serialize(const K& enum_value, const std::map<K, T>& map, const T& default_value = {})
	{
		if (auto itFind = map.find(enum_value); itFind != map.cend())
			return fig::string { itFind->second };
		return default_value;
	}

	template <typename K, typename T, std::size_t N>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline constexpr fig::string enum_serialize(const K& enumValue, const std::array<std::pair<K, T>, N>& map, const T& defaultValue = {})
	{
		for (const auto& [key, value] : map)
		{
			if (key == enumValue)
				return fig::string { value };
		}
		return fig::string { defaultValue };
	}

	template <typename K, typename T>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline fig::string enum_serialize_flags(const EnumFlags<K>& flags, const std::map<K, T>& mapping)
	{
		return encode_csv(flags.Serialized(mapping));
	}

	template <typename K, typename T, std::size_t N>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline fig::string enum_serialize_flags(const EnumFlags<K>& flags, const std::array<std::pair<K, T>, N>& mapping)
	{
		return encode_csv(flags.Serialized(mapping));
	}

	template <typename K, typename T>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline constexpr K enum_deserialize(const T& enum_value, const std::map<K, T>& mapping, const K& default_value = {})
	{
		if (auto key = find_key(mapping, enum_value); key.has_value())
			return key.value();
		return default_value;
	}

	template <typename K, typename T, std::size_t N>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline constexpr K enum_deserialize(fig::string_view name, const std::array<std::pair<K, T>, N>& map, const K& defaultValue = {})
	{
		for (const auto& [key, value] : map)
		{
			if (value == name)
				return key;
		}
		return defaultValue;
	}

	template <typename K, typename T>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline std::optional<K> try_enum_deserialize(const T& enum_value, const std::map<K, T>& mapping)
	{
		return find_key(mapping, enum_value);
	}

	template <typename K, typename T, std::size_t N>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline constexpr std::optional<K> try_enum_deserialize(fig::string_view name, const std::array<std::pair<K, T>, N>& map)
	{
		for (const auto& [key, value] : map)
		{
			if (value == name)
				return key;
		}
		return std::nullopt;
	}

	template <typename K, typename T>
		requires std::is_enum_v<K>
	inline EnumFlags<K> enum_deserialize_flags(fig::string_view value, const std::map<K, T>& mapping)
	{
		return EnumFlags<K>::Deserialize(decode_csv(value), mapping);
	}

	template <typename K, typename T, std::size_t N>
		requires std::is_enum_v<K> and std::constructible_from<fig::string, T>
	inline EnumFlags<K> enum_deserialize_flags(const fig::string& value, const std::array<std::pair<K, T>, N>& mapping)
	{
		return EnumFlags<K>::Deserialize(decode_csv(value), mapping);
	}

#if _DEBUG || _CONSOLE
	#define DEBUG_MEASURE_BEGIN(LABEL) MeasureTime((LABEL), [&](){
	#define DEBUG_MEASURE_END() });
#else
	#define DEBUG_MEASURE_BEGIN(LABEL)
	#define DEBUG_MEASURE_END()
#endif

	template<class Range, class KeyFn>
	auto group_by(const Range& range, KeyFn keyFn)
	{
		using T = std::ranges::range_value_t<Range>;
		using Key = std::decay_t<std::invoke_result_t<KeyFn, T const&>>;

		std::unordered_map<Key, std::vector<T>> groups;
		for (auto const& element : range)
			groups[keyFn(element)].push_back(element);

		return groups;
	}

	template<class KeyFn>
	struct GroupByAdaptor
	{
		KeyFn keyFn;
	};

	template<class KeyFn>
	auto group_by(KeyFn keyFn)
	{
		return GroupByAdaptor<KeyFn>{ keyFn };
	}

	template<std::ranges::range Range, class KeyFn>
	auto operator|(Range&& range, GroupByAdaptor<KeyFn> adaptor)
	{
		return group_by(range, adaptor.keyFn);
	}

	template<typename T>
	constexpr void queue_clear(std::queue<T>& q)
	{
		std::queue<T> empty;
		std::swap(q, empty);
	}

	template<typename T>
	constexpr void stack_clear(std::stack<T>& q)
	{
		std::stack<T> empty;
		std::swap(q, empty);
	}

	template <typename T>
	struct span_temp_storage
	{
		using value_type = std::ranges::range_value_t<T>;
		T storage;

		operator std::span<value_type>() noexcept { return std::span<value_type> { storage }; }
		operator std::span<const value_type>() const noexcept { return std::span<const value_type> { storage }; }
	};

	template <std::ranges::input_range Range>
	auto make_span(Range&& range)
	{
		using T = std::ranges::range_value_t<Range>;
		std::vector<T> storage { std::ranges::begin(range), std::ranges::end(range) };
		return span_temp_storage<std::vector<T>> { 
			.storage = std::move(storage)
		};
	}

	template <typename T>
		requires (not std::ranges::range<T>)
	auto make_span(T& value)
	{
		return std::span { &value, 1 };
	}

	template<class T, std::size_t N>
	constexpr std::span<T, N> make_span(std::array<T, N>& arr) noexcept
	{
		return arr;
	}

	template<class T, std::size_t N>
	constexpr std::span<const T, N> make_span(const std::array<T, N>& arr) noexcept
	{
		return arr;
	}


	template <typename T>
		requires (not std::ranges::range<T>)
	auto make_span(const T& value)
	{
		return std::span<const T> { &value, 1 };
	}

	inline fig::path filename_from_uuid(const fig::uuid& id)
	{
		return fig::path((fig::string)id
			| std::ranges::views::filter([](char c) { return c != '-'; })
			| std::ranges::to<fig::string>());
	}

	inline float& step_alpha(float& fAlpha, float fTargetAlpha, float fDelta)
	{
		constexpr float kThreshold = 0.02f;
		if (not flt_eq(fAlpha, fTargetAlpha))
		{
			if (fTargetAlpha > fAlpha)
			{
				if (fAlpha = fAlpha + (fTargetAlpha - fAlpha) * fDelta; fAlpha > fTargetAlpha - kThreshold)
					fAlpha = fTargetAlpha;
			}
			else if (fTargetAlpha < fAlpha)
			{
				if (fAlpha = fAlpha + (fTargetAlpha - fAlpha) * fDelta; fAlpha < fTargetAlpha + kThreshold)
					fAlpha = fTargetAlpha;
			}
		}
		return fAlpha;
	}

	template <typename T>
	constexpr T inverse_lerp(T min, T max, T value)
	{
		if (min == max)
			return T { 0 };

		return (value - min) / (max - min);
	}

	template <std::ranges::input_range R, typename T = std::ranges::range_value_t<R>>
	constexpr std::optional<T> take_first(R&& r)
	{
		auto it = std::ranges::begin(r);
		if (it != std::ranges::end(r))
			return *it;
		return std::nullopt;
	}

	template <std::ranges::input_range R, typename T = std::ranges::range_value_t<R>>
	constexpr T& take_first(R&& r, T&& defaultValue)
	{
		auto it = std::ranges::begin(r);
		if (it != std::ranges::end(r))
			return *it;
		return defaultValue;
	}

	template<typename T>
	concept HasEmpty =
		requires (const T t) { { t.empty() } -> std::same_as<bool>; };

	template <HasEmpty T>
	constexpr bool non_empty(const T& value) noexcept { return not value.empty(); }
}
