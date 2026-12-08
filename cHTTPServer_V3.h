#pragma once

#include "httplib.h"
#include "cBaseWorker_V2.h"

#include <chrono>
#include <cstdint>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

/**
  cHTTPServer_V3

  Header-only cpp-httplib server integrated with cBaseWorker_V2. Configure
  routes and server options through server() before calling startThread().
*/
class cHTTPServer_V3 : public cBaseWorker_V2
{
public:
    using server_type = httplib::Server;
    using request_type = httplib::Request;
    using response_type = httplib::Response;
    using handler_type = server_type::Handler;

    explicit cHTTPServer_V3(
        std::string name,
        std::uint16_t port = 0U,
        std::string bindAddress = "0.0.0.0");
    ~cHTTPServer_V3() noexcept override;

    cHTTPServer_V3(const cHTTPServer_V3 &) = delete;
    cHTTPServer_V3 &operator=(const cHTTPServer_V3 &) = delete;
    cHTTPServer_V3(cHTTPServer_V3 &&) = delete;
    cHTTPServer_V3 &operator=(cHTTPServer_V3 &&) = delete;

    [[nodiscard]] server_type &server() noexcept { return m_server; }
    [[nodiscard]] const server_type &server() const noexcept { return m_server; }

    void setBindAddress(std::string address)
    {
        if (isRunning())
            return;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_bindAddress = std::move(address);
    }

    void setPort(std::uint16_t port) noexcept
    {
        if (isRunning())
            return;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_configuredPort = port;
    }

    [[nodiscard]] std::string bindAddress() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_bindAddress;
    }

    [[nodiscard]] std::uint16_t configuredPort() const noexcept
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_configuredPort;
    }

    [[nodiscard]] std::uint16_t listeningPort() const noexcept
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_listeningPort;
    }

    [[nodiscard]] std::string lastError() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_lastError;
    }

    [[nodiscard]] bool startThread(duration_type waitForStartTimeout = kDefaultWaitTimeout)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_listeningPort = 0U;
            m_startResolved = false;
            m_startSucceeded = false;
            m_lastError.clear();
        }

        if (!cBaseWorker_V2::startThread(duration_type::zero()))
            return false;
        if (waitForStartTimeout == duration_type::zero())
            return true;
        return waitUntilListening(waitForStartTimeout);
    }

    [[nodiscard]] bool startThread(std::uint16_t waitForStartTimeoutMilliSec)
    {
        return startThread(duration_type{waitForStartTimeoutMilliSec});
    }

protected:
    bool preRun() override { return true; }

    void run() override
    {
        std::string address;
        std::uint16_t port;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            address = m_bindAddress;
            port = m_configuredPort;
        }

        bool bound = false;
        try
        {
            if (port == 0U)
            {
                const int selectedPort = m_server.bind_to_any_port(address);
                if (selectedPort > 0)
                {
                    port = static_cast<std::uint16_t>(selectedPort);
                    bound = true;
                }
            }
            else
            {
                bound = m_server.bind_to_port(address, static_cast<int>(port));
            }

            if (!bound)
            {
                resolveStart(false, 0U, "Failed to bind HTTP server to " + address + ":" + std::to_string(m_configuredPort));
                return;
            }

            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_listeningPort = port;
            }
            updateHeartbeat();

            if (!stopRequested())
                (void)m_server.listen_after_bind();
        }
        catch (const std::exception &error)
        {
            resolveStart(false, 0U, error.what());
            throw;
        }
        catch (...)
        {
            resolveStart(false, 0U, "Unhandled cpp-httplib server exception");
            throw;
        }

        if (!stopRequested())
        {
            resolveStart(false, 0U, "HTTP server stopped unexpectedly");
        }
    }

    void stopTriggered() override { m_server.stop(); }

private:
    void resolveStart(bool success, std::uint16_t port, std::string error)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_startResolved)
            {
                if (!error.empty())
                    m_lastError = std::move(error);
                return;
            }
            m_startResolved = true;
            m_startSucceeded = success;
            m_listeningPort = success ? port : 0U;
            m_lastError = std::move(error);
        }
        m_startCondition.notify_all();
    }

    [[nodiscard]] bool waitUntilListening(duration_type timeout)
    {
        const auto deadline = clock_type::now() + timeout;
        for (;;)
        {
            if (m_server.is_running())
            {
                std::uint16_t port;
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    port = m_listeningPort;
                }
                resolveStart(true, port, {});
            }

            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_startResolved)
                    return m_startSucceeded;
            }

            if (clock_type::now() >= deadline)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }

        requestStop();
        return false;
    }

    server_type m_server;
    mutable std::mutex m_mutex;
    std::condition_variable m_startCondition;
    std::string m_bindAddress;
    std::uint16_t m_configuredPort{0U};
    std::uint16_t m_listeningPort{0U};
    bool m_startResolved{false};
    bool m_startSucceeded{false};
    std::string m_lastError;
};

inline cHTTPServer_V3::cHTTPServer_V3(
    std::string name,
    std::uint16_t port,
    std::string bindAddress)
    : cBaseWorker_V2(std::move(name)),
      m_bindAddress(std::move(bindAddress)),
      m_configuredPort(port)
{
}

inline cHTTPServer_V3::~cHTTPServer_V3() noexcept
{
    (void)stopThread();
}
