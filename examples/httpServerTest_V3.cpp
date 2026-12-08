#include <iostream>
#include <string>

#include "cHTTPServer_V3.h"

int main()
{
  cHTTPServer_V3 server("TestHTTPServer_V3", 8083U);

  server.server().Get("^/health$", [](const httplib::Request &, httplib::Response &response)
                      { response.set_content("ok-v3\n", "text/plain; charset=utf-8"); });

  server.server().Post("^/echo$", [](const httplib::Request &request, httplib::Response &response)
                       { response.set_content(request.body, "text/plain; charset=utf-8"); });

  server.server().set_error_handler(
      [](const httplib::Request &, httplib::Response &response)
      {
        response.set_content("Route not found\n", "text/plain; charset=utf-8");
        response.status = 404;
      });

  if (!server.startThread(5000U))
  {
    std::cerr << "Failed to start HTTP V3 server: " << server.lastError() << std::endl;
    return 1;
  }

  std::cout << "HTTP V3 server listening on port " << server.listeningPort() << std::endl;
  std::cout << "Try: curl http://127.0.0.1:" << server.listeningPort() << "/health" << std::endl;
  std::cout << "Try: curl -X POST http://127.0.0.1:" << server.listeningPort()
            << "/echo -d 'hello'" << std::endl;
  std::cout << "Press ENTER to stop." << std::endl;

  std::string line;
  std::getline(std::cin, line);

  if (!server.stopThread(5000U))
  {
    std::cerr << "Failed to stop HTTP V3 server cleanly" << std::endl;
    return 1;
  }

  std::cout << "HTTP V3 server stopped" << std::endl;
  return 0;
}
