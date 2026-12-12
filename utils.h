#ifndef UTILS_H
#define UTILS_H

#include <QObject>
#include <QScopedPointer>
#include <QtGlobal>

class ConnectGuard
{
    QMetaObject::Connection _connection;

public:
    template<typename Func1, typename Func2>
    ConnectGuard(
        const typename QtPrivate::FunctionPointer<Func1>::Object * sender,
        Func1 signal,
        const typename QtPrivate::ContextTypeForFunctor<Func2>::ContextType * context,
        Func2 && slot)
        : _connection(QObject::connect(sender, signal, context, static_cast<Func2 &&>(slot)))
    {}

    template<typename Func1, typename Func2>
    ConnectGuard(
        const typename QtPrivate::FunctionPointer<Func1>::Object * sender,
        Func1 signal,
        Func2 && slot)
        : _connection(QObject::connect(sender, signal, static_cast<Func2 &&>(slot)))
    {}

    ConnectGuard(const ConnectGuard &) = delete;
    ConnectGuard & operator=(const ConnectGuard &) = delete;

    ConnectGuard(ConnectGuard && other)
        : _connection(static_cast<QMetaObject::Connection &&>(other._connection))
    {}

    ~ConnectGuard() { QObject::disconnect(_connection); }
};

template<typename T>
class Connectable
{
    QScopedPointer<T> t_;
    QMetaObject::Connection connection_;
    bool connected_ = false;

public:
    explicit Connectable(T * t = nullptr)
        : t_(t)
    {}
    Connectable(Connectable && other) = delete;
    Connectable & operator = (Connectable && other) = delete;
    ~Connectable() { disconnect(); }

    void reset(T * t = nullptr)
    {
        if (t != t_.data()) {
            disconnect();
            t_.reset(t);
        }
    }

    T * operator->() { return t_.operator->(); }
    T const * operator->() const { return t_.operator->(); }

    template<typename Func1, typename Func2>
    void connect(
        Func1 signal,
        const typename QtPrivate::ContextTypeForFunctor<Func2>::ContextType * context,
        Func2 && slot)
    {
        Q_ASSERT(!connected_);
        Q_ASSERT(t_);
        if (!connected_ && t_) {
            connection_ = QObject::connect(t_.data(), signal, context, static_cast<Func2 &&>(slot));
            connected_ = true;
        }
    }

    void disconnect()
    {
        if (connected_) {
            QObject::disconnect(connection_);
            connected_ = false;
        }
    }

    operator bool() const { return !t_.isNull(); }
    bool operator!() const { return !operator bool(); }
};

#endif // UTILS_H
