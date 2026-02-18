#pragma once

#include <stdexcept>
#include <utility>
#include <vector>

template <typename T>
class RingBuffer final {
public:
    template <typename RingBufT, typename ValueT, bool kIsReverse>
    class Iterator;

    template <typename RingBufT, typename ValueT, bool kIsReverse>
    friend class Iterator;

    using value_type = T;
    using size_type = size_t;

    using reference = value_type&;
    using const_reference = value_type const&;

    using pointer = value_type*;
    using const_pointer = value_type const*;

    using iterator = Iterator<RingBuffer, value_type, false>;
    using const_iterator = Iterator<RingBuffer const, value_type const, false>;
    using reverse_iterator = Iterator<RingBuffer, value_type, true>;
    using const_reverse_iterator = Iterator<RingBuffer const, value_type const, true>;

    template <typename RingBufT, typename ValueT, bool kIsReverse>
    class Iterator final {
    public:
        using value_type = ValueT;

        Iterator& operator++()
        {
            if constexpr (kIsReverse) {
                --this->m_index;
            }
            else {
                ++this->m_index;
            }
            return *this;
        }

        value_type& operator*() { return const_cast<value_type&>(*std::as_const(*this)); }

        value_type const& operator*() const { return m_ring->m_vec[m_ring->index(m_index)]; }

        bool operator!=(Iterator const& rhs) const { return m_index != rhs.m_index; }

    private:
        friend class RingBuffer;

        Iterator(RingBufT& ring, ssize_t index)
        : m_ring(&ring)
        , m_index(index)
        {
        }

        RingBufT* m_ring = nullptr;
        ssize_t m_index = 0;
    };

    explicit RingBuffer(size_type n)
    : m_vec(n)
    {
    }

    explicit RingBuffer(size_type n, T const& value)
    : m_vec(n, value)
    , m_size(n)
    {
    }

    RingBuffer(std::initializer_list<T> list)
    : m_vec(std::move(list))
    {
    }

    template <typename IterT>
    RingBuffer(IterT begin, IterT end)
    : m_vec(begin, end)
    , m_size(m_vec.size())
    {
    }

    RingBuffer() noexcept = default;
    RingBuffer(RingBuffer const& rb) = default;
    RingBuffer& operator=(RingBuffer const& rb) = default;
    RingBuffer(RingBuffer&& rb) noexcept = default;
    RingBuffer& operator=(RingBuffer&& rb) noexcept = default;
    ~RingBuffer() noexcept = default;

    /// iterators
    iterator begin() { return iterator(*this, 0); }

    iterator end() { return iterator(*this, signed_size()); }

    const_iterator begin() const { return const_iterator(*this, 0); }

    const_iterator end() const { return const_iterator(*this, signed_size()); }

    const_iterator cbegin() const { return const_iterator(*this, 0); }

    const_iterator cend() const { return const_iterator(*this, signed_size()); }

    reverse_iterator rbegin() { return reverse_iterator(*this, last_index()); }

    reverse_iterator rend() { return reverse_iterator(*this, last_index() - signed_size()); }

    const_reverse_iterator rbegin() const { return const_reverse_iterator(*this, last_index()); }

    const_reverse_iterator rend() const { return const_reverse_iterator(*this, last_index() - signed_size()); }

    const_reverse_iterator crbegin() const { return const_reverse_iterator(*this, last_index()); }

    const_reverse_iterator crend() const { return const_reverse_iterator(*this, last_index() - signed_size()); }

    /// capacity
    size_type size() const { return m_size; }

    size_type capacity() const { return m_vec.size(); }

    bool empty() const { return size() == 0; }

    void resize(size_type size) { normalize(size); }

    /// element access
    value_type& at(size_type i) { return const_cast<value_type&>(std::as_const(*this).at(i)); }

    value_type const& at(size_type i) const
    {
        if (empty()) {
            throw std::runtime_error("no value to access");
        }
        return this->operator[](i);
    }

    value_type& operator[](size_type i) { return const_cast<value_type&>(std::as_const(*this).operator[](i)); }

    value_type const& operator[](size_type i) const { return m_vec[index(static_cast<ssize_t>(i))]; }

    value_type& front() { return const_cast<value_type&>(std::as_const(*this).front()); }

    value_type const& front() const { return this->operator[](0); }

    value_type& back() { return const_cast<value_type&>(std::as_const(*this).back()); }

    value_type const& back() const { return this->operator[](static_cast<size_type>(last_index())); }

    value_type* data() { return const_cast<value_type*>(std::as_const(*this).data()); }

    value_type const* data() const { return m_vec.data(); }

    /// modifiers
    void clear()
    {
        m_vec.clear();
        m_head = 0;
        m_size = 0;
    }

    void push_front(value_type value)
    {
        if (capacity() == 0) {
            return;
        }
        m_head = index(-1);
        m_vec[m_head] = std::move(value);
        if (!full()) {
            ++m_size;
        }
    }

    void push_back(value_type value)
    {
        if (capacity() == 0) {
            return;
        }
        if (full()) {
            m_vec[m_head] = std::move(value);
            m_head = index(1);
        }
        else {
            m_vec[index(signed_size())] = std::move(value);
            ++m_size;
        }
    }

    value_type pop_front()
    {
        if (empty()) {
            throw std::runtime_error("no value to pop");
        }
        --m_size;
        value_type value = std::move(m_vec[m_head]);
        m_head = index(1);
        return value;
    }

    value_type pop_back()
    {
        if (empty()) {
            throw std::runtime_error("no value to pop");
        }
        --m_size;
        size_type const i = index(signed_size());
        value_type value = std::move(m_vec[i]);
        return value;
    }

    void normalize() { normalize(capacity()); }

private:
    static ssize_t floor_mod(ssize_t a, ssize_t b)
    {
        ssize_t const adjustment = (a < 0) * (b - 1);
        return ((a - adjustment) % b) + adjustment;
    }

    void normalize(size_type new_capacity)
    {
        std::vector<value_type> vec(new_capacity);
        size_type const smallest = std::min(new_capacity, size());
        for (auto i = 0u; i < smallest; ++i) {
            vec[i] = std::move(this->operator[](i));
        }
        m_vec = std::move(vec);
        m_head = 0;
        m_size = smallest;
    }

    size_type index(ssize_t i) const
    {
        return static_cast<size_t>(floor_mod(static_cast<ssize_t>(m_head) + i, static_cast<ssize_t>(capacity())));
    }

    ssize_t signed_size() const { return static_cast<ssize_t>(size()); }

    ssize_t last_index() const { return signed_size() - 1; }

    bool full() const { return size() == capacity(); }

    std::vector<value_type> m_vec;
    size_type m_head = 0;
    size_type m_size = 0;
};
