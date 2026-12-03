#pragma once

#include "hk/diag/SourceLocation.h"
#include "hk/types.h"
#include "hk/util/TemplateString.h"
#include "hk/util/Tuple.h"

namespace hk {

#if HK_RESULT_ADVANCED
    namespace detail {

        /**
         * @brief Location where a result was constructed or checked.
         * Stored in a global array.
         */
        struct ResultDebugReference {
            using Ref = u16;

            const char* sourceFile = nullptr;
            const char* expr = nullptr;
            u32 sourceLine : 26 = 0;
            u16 sourceColumn : 12 = 0;
            Ref parentRef : 10 = 0;

            const ResultDebugReference* getParent() const { return this->parentRef != 0 ? &get(this->parentRef) : nullptr; }
            size calcNumParents() const {
                const ResultDebugReference* next = getParent();
                size numParents = 0;

                while (next != nullptr) {
                    numParents++;
                    next = next->getParent();
                }

                return numParents;
            }

            constexpr static size cMaxDebugRefs = bit(10) - 1;

            static Tuple<Ref, ResultDebugReference&> allocate();
            static ResultDebugReference& get(Ref idx);
        } __attribute__((packed));

    } // namespace detail
#endif

    template <typename T>
    class ValueOrResult;

    struct Result;

    /**
     * @brief Value representing the result of an operation.
     *
     * When the value is ResultSuccess(), the operation was successful.
     * Otherwise, a module and description code can be retrieved to determine the error.
     */
    class ResultBase {

        // BOOOOOOOOOOOORIIIING
        static constexpr u32 makeResult(int module, int description, int debugRef) {
            return (module & bits(9)) | (description & bits(13)) << 9 | (debugRef & bits(10)) << 22;
        }

        static constexpr u32 maskOutDebugRef(u32 value) { return value & bits(22); }

#if HK_RESULT_ADVANCED
        constexpr detail::ResultDebugReference::Ref getDebugRef() const { return this->value >> 22; }

        static constexpr ResultBase makeWithInfo(ResultBase value, const detail::ResultDebugReference& inInfo) {
            if (value.getModule() == 0 && value.getModule() == value.getDescription())
                return makeResult(0, 0, 0);

            if consteval {
                return value;
            }

            auto [ref, info] = detail::ResultDebugReference::allocate();

            ResultBase out = makeResult(value.getModule(), value.getDescription(), ref);

            info = inInfo;
            info.parentRef = value.getDebugRef();

            return out;
        }
#endif

    public:
        friend Result;

        u32 value = 0;

        enum class NoMask { };

        constexpr ResultBase() = default;
        constexpr ResultBase(const ResultBase& other) = default;
        constexpr ResultBase(const Result& other);
        constexpr ResultBase(NoMask, const Result& other);
        constexpr ResultBase(u32 value)
            : value(value) { }
        constexpr ResultBase(int module, int description)
            : ResultBase(makeResult(module, description, 0)) { }

        constexpr u32 getValue() const { return this->value; }

        constexpr operator u32() const { return getValue(); }
        constexpr operator bool() const { return failed(); }
        template <typename T>
        constexpr operator ValueOrResult<T>() const;
        constexpr ResultBase operator and(const ResultBase& rhs) const { return failed() ? *this : rhs; }

        constexpr int getModule() const { return this->value & bits(9); }
        constexpr int getDescription() const { return (this->value >> 9) & bits(13); }

        constexpr bool operator==(const ResultBase& rhs) const { return rhs.getValue() == this->getValue(); }

        constexpr bool succeeded() const { return this->getValue() == 0; }
        constexpr bool failed() const { return !succeeded(); }
    };

    static_assert(std::is_trivially_copyable_v<ResultBase>);

#if NNSDK
    using ResultNN = ResultBase;
#endif

    struct Result : ResultBase {
        constexpr Result()
            : ResultBase() { }
        constexpr Result(const ResultBase& other)
            : ResultBase(other) { }
        constexpr Result(u32 value)
            : ResultBase(maskOutDebugRef(value)) { }
        constexpr Result(int module, int description)
            : ResultBase(makeResult(module, description, 0)) { }

        constexpr u32 getValue() const { return maskOutDebugRef(this->value); }

        constexpr operator u32() const { return getValue(); }
        using ResultBase::operator bool;
        template <typename T>
        constexpr operator ValueOrResult<T>() const;
        constexpr Result operator and(const Result& rhs) const { return failed() ? *this : rhs; }
        constexpr Result operator and(const ResultBase& rhs) const { return rhs.failed() ? rhs : *this; }

        using ResultBase::getDescription;
        using ResultBase::getModule;

        constexpr bool operator==(const Result& rhs) const { return rhs.getValue() == this->getValue(); }
        constexpr bool operator==(const ResultBase& rhs) const { return rhs.getValue() == this->getValue(); }

        using ResultBase::failed;
        using ResultBase::succeeded;

#if HK_RESULT_ADVANCED
        hk_noinline constexpr Result(ResultBase value, const char* expr, const char* sourceFile, u32 line, u16 column)
            : ResultBase(ResultBase::makeWithInfo(value, { .sourceFile = sourceFile, .expr = expr, .sourceLine = u32(line), .sourceColumn = column })) { }

        const detail::ResultDebugReference* getInfo() const { return this->getDebugRef() != 0 ? &detail::ResultDebugReference::get(this->getDebugRef()) : nullptr; }

        const char* getExpr() const {
            const auto* info = getInfo();
            return info != nullptr ? info->expr : nullptr;
        }

        const char* getFile() const {
            const auto* info = getInfo();
            return info != nullptr ? info->sourceFile : nullptr;
        }

        u32 getLine() const {
            const auto* info = getInfo();
            return info != nullptr ? info->sourceLine : -1;
        }

        u16 getColumn() const {
            const auto* info = getInfo();
            return info != nullptr ? info->sourceColumn : -1;
        }
#endif
    };

    constexpr ResultBase::ResultBase(const Result& other)
        : value(maskOutDebugRef(other.value)) { }
    constexpr ResultBase::ResultBase(NoMask, const Result& other)
        : value(other.value) { }

#if HK_RESULT_ADVANCED
#define MAKE_RESULT_IMPL(VALUE, EXPR, FILE, LINE, COLUMN) ::hk::Result(::hk::ResultBase(::hk::ResultBase::NoMask(), VALUE), EXPR, FILE, LINE, COLUMN)
#define MAKE_RESULT(VALUE, ...) ::hk::Result(::hk::ResultBase(::hk::ResultBase::NoMask(), VALUE __VA_OPT__(, ) __VA_ARGS__), #VALUE __VA_OPT__(",") #__VA_ARGS__, __FILE__, __LINE__, ::hk::diag::SourceLocation::current().column())
#else
#define MAKE_RESULT_IMPL(VALUE, EXPR, FILE, LINE, COLUMN) ::hk::Result(::hk::ResultBase(::hk::ResultBase::NoMask(), VALUE))
#define MAKE_RESULT(VALUE, ...) ::hk::Result(::hk::ResultBase(::hk::ResultBase::NoMask(), VALUE __VA_OPT__(, ) __VA_ARGS__))
#endif

#define MAKE_SUCCESS() ::hk::Result(0)

    template <int Module, int Description>
    class ResultV : public ResultBase {
    public:
        constexpr ResultV()
            : ResultBase(Module, Description) { }

        ResultV(u32 value) = delete;
        ResultV(int module, int description) = delete;
    };

    template <u32 Min, u32 Max>
    struct ResultRange {
        static constexpr bool includes(ResultBase value) {
            u32 intval = value;
            return intval >= Min && intval <= Max;
        }
    };

    template <int Module>
    struct ResultModule {
        constexpr static int cModule = Module;
    };

#define HK_RESULT_MODULE(ID)                   \
    namespace _hk_result_id_namespace {        \
        using Module = ::hk::ResultModule<ID>; \
    }

/**
 * @brief Define a range for result types to be used in current module.
 *
 */
#define HK_DEFINE_RESULT_RANGE(NAME, MIN, MAX) using ResultRange##NAME = ::hk::ResultRange<::hk::ResultV<_hk_result_id_namespace::Module::cModule, MIN>().getValue(), ::hk::ResultV<_hk_result_id_namespace::Module::cModule, MAX>().getValue()>;

#ifndef HK_DEFINE_RESULT
/**
 * @brief Define a result type for the current module.
 *
 */
#define HK_DEFINE_RESULT(NAME, DESCRIPTION) \
    using Result##NAME = ::hk::ResultV<_hk_result_id_namespace::Module::cModule, DESCRIPTION>;
#endif

    template <typename ResultType>
    hk_alwaysinline bool isResult(ResultBase value) {
        return value == ResultType();
    }

#ifndef INCLUDE_HK_DETAIL_DEFAULTRESULTS

#define INCLUDE_HK_DETAIL_DEFAULTRESULTS
#include "hk/detail/DefaultResults.ih"
#undef INCLUDE_HK_DETAIL_DEFAULTRESULTS

    namespace detail {

        template <typename Result, typename T, util::TemplateString Expr, util::TemplateString File, u32 Line, u16 Col>
        struct ResultChecker {
            hk_alwaysinline static constexpr Result check(T&& value) { return MAKE_RESULT_IMPL(Result(value), Expr.value, File.value, Line, Col); }
        };

        template <typename Result, typename T, util::TemplateString Expr, util::TemplateString File, u32 Line, u16 Col>
        struct ResultChecker<Result, T*, Expr, File, Line, Col> {
            hk_alwaysinline static constexpr Result check(T* value) {
                if (value != nullptr)
                    return MAKE_RESULT_IMPL(ResultSuccess(), Expr.value, File.value, Line, Col);
                else
                    return MAKE_RESULT_IMPL(ResultNoValue(), Expr.value, File.value, Line, Col);
            }
        };

        template <typename T>
        struct TryResultType {
            using Type = Result;
        };

        template <>
        struct TryResultType<ResultBase> {
            using Type = ResultBase;
        };

    } // namespace detail

#endif // INCLUDE_HK_DETAIL_DEFAULTRESULTS

    namespace detail {

        template <LambdaType L>
        struct ScopedResultFailureCallback {
            hk_alwaysinline constexpr ScopedResultFailureCallback(L&& func, const bool& failed)
                : mCallback(func)
                , mFailed(failed) { }

            hk_alwaysinline constexpr ~ScopedResultFailureCallback() {
                if (mFailed)
                    mCallback();
            }

        private:
            L mCallback;
            const bool& mFailed;
        };

        struct MakeResultFailureCallback {
            hk_alwaysinline constexpr MakeResultFailureCallback(const bool& failed)
                : mFailed(failed) { }

            template <LambdaType L>
            hk_alwaysinline constexpr ScopedResultFailureCallback<L> operator+(L&& func) {
                return ScopedResultFailureCallback(forward<L>(func), mFailed);
            }

        private:
            const bool& mFailed;
        };

        namespace DefaultFailedByResult {
            struct DefaultFailedByResult {
                constexpr void operator=(bool) const { /* ... */ }
            };

            constexpr DefaultFailedByResult _FailedByResult;
        } // namespace DefaultFailedByResult

    } // namespace detail

/** Call in head of function if you're going to use HK_ON_RESULT_FAIL in it. */
#define HK_ON_RESULT_FAIL_SETUP() bool _FailedByResult = false

/**
 * @brief Execute block if HK_TRY or HK_CHECK fails.
 */
#define HK_ON_RESULT_FAIL auto CONCAT(CONCAT(_ResultFailureCallback, __LINE__), __COUNTER__) = ::hk::detail::MakeResultFailureCallback(_FailedByResult) + [&]()

/**
 * @brief Returns RESULT and calls failure callbacks if it is a failed Result.
 */
#define HK_THROW(RESULT, ...)                                                \
    do {                                                                     \
        auto&& _value_temp = RESULT __VA_OPT__(, ) __VA_ARGS__;              \
        using _ValueT = ::hk::util::tRemoveReference<decltype(_value_temp)>; \
        using _ResultT = ::hk::detail::TryResultType<_ValueT>::Type;         \
                                                                             \
        const _ResultT _result_temp = ::forward<_ValueT>(_value_temp);       \
        if (_result_temp.failed()) {                                         \
            using namespace ::hk::detail::DefaultFailedByResult;             \
            _FailedByResult = true;                                          \
        }                                                                    \
        return _result_temp;                                                 \
    } while (false)

/**
 * @brief Return if Result within expression is unsuccessful. Keeps value of expression.
 * If expression is pointer, return ResultNoValue() if it is nullptr.
 * Function must return Result.
 * See HK_TRY in ValueOrResult.h.
 */
#define HK_TRY(VALUE, ...)                                                                                                                                                                      \
    ({                                                                                                                                                                                          \
        constexpr static u16 _column = ::hk::diag::SourceLocation::current().column() - __builtin_strlen(#VALUE __VA_OPT__(",") #__VA_ARGS__);                                                  \
                                                                                                                                                                                                \
        auto&& _value_temp = VALUE __VA_OPT__(, ) __VA_ARGS__;                                                                                                                                  \
        using _ValueT = ::hk::util::tRemoveReference<decltype(_value_temp)>;                                                                                                                    \
        using _ResultT = ::hk::detail::TryResultType<_ValueT>::Type;                                                                                                                            \
                                                                                                                                                                                                \
        const _ResultT _result_temp = ::hk::detail::ResultChecker<_ResultT, _ValueT, #VALUE __VA_OPT__(",") #__VA_ARGS__, __FILE__, __LINE__, _column>::check(::forward<_ValueT>(_value_temp)); \
        if (_result_temp.failed()) {                                                                                                                                                            \
            using namespace ::hk::detail::DefaultFailedByResult;                                                                                                                                \
            _FailedByResult = true;                                                                                                                                                             \
            return _result_temp;                                                                                                                                                                \
        }                                                                                                                                                                                       \
        ::move(_value_temp);                                                                                                                                                                    \
    })

/**
 * @brief Return if Result within expression is unsuccessful.
 * Function must return Result.
 */
#define HK_CHECK(VALUE, ...)                                                                                                                                                                    \
    do {                                                                                                                                                                                        \
        constexpr static u16 _column = ::hk::diag::SourceLocation::current().column() - __builtin_strlen(#VALUE __VA_OPT__(",") #__VA_ARGS__);                                                  \
                                                                                                                                                                                                \
        auto&& _value_temp = VALUE __VA_OPT__(, ) __VA_ARGS__;                                                                                                                                  \
        using _ValueT = ::hk::util::tRemoveReference<decltype(_value_temp)>;                                                                                                                    \
        using _ResultT = ::hk::detail::TryResultType<_ValueT>::Type;                                                                                                                            \
                                                                                                                                                                                                \
        const _ResultT _result_temp = ::hk::detail::ResultChecker<_ResultT, _ValueT, #VALUE __VA_OPT__(",") #__VA_ARGS__, __FILE__, __LINE__, _column>::check(::forward<_ValueT>(_value_temp)); \
        if (_result_temp.failed()) {                                                                                                                                                            \
            using namespace ::hk::detail::DefaultFailedByResult;                                                                                                                                \
            _FailedByResult = true;                                                                                                                                                             \
            return _result_temp;                                                                                                                                                                \
        }                                                                                                                                                                                       \
    } while (false)

/**
 * @brief Return a Result expression if CONDITION is false.
 * Function must return Result.
 */
#define HK_UNLESS(CONDITION, RESULT)                           \
    {                                                          \
        const bool _condition_temp = (CONDITION);              \
        const ::hk::Result _result_temp = MAKE_RESULT(RESULT); \
        if (_condition_temp == false)                          \
            return _result_temp;                               \
    }

} // namespace hk
