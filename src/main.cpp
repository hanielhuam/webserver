/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   main.cpp                                           :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: hmacedo- <hanielhuam@hotmail.com>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/12/12 14:47:00 by hmacedo-          #+#    #+#             */
/*   Updated: 2026/12/12 14:47:18 by hmacedo-         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#include <iostream>
#include <string>
#include <sstream>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define PORT 8080
#define BACKLOG 10

int	main(int argc, char **argv)
{
	(void) argc;
	(void) argv;

	int	server_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (server_fd < 0)
	{
		std::cerr << "Error: socket failed" << std::endl;
		return (1);
	}

	int	opt = 1;
	if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0)
	{
		std::cerr << "Error: setsockopt failed" << std::endl;
		close(server_fd);
		return (1);
	}

	sockaddr_in	addr;
	std::memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = INADDR_ANY;
	addr.sin_port = htons(PORT);

	if (bind(server_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
	{
		std::cerr << "Error: bind failed" << std::endl;
		close(server_fd);
		return (1);
	}
	if (listen(server_fd, BACKLOG) < 0)
	{
		std::cerr << "Error: listen failed" << std::endl;
		close(server_fd);
		return (1);
	}
	std::cout << "Listening on http://localhost:" << PORT << std::endl;

	while (true)
	{
		int	client_fd = accept(server_fd, NULL, NULL);
		if (client_fd < 0)
		{
			std::cerr << "Error: accept failed" << std::endl;
			continue ;
		}

		char	buffer[4096];
		ssize_t	n = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
		if (n > 0)
		{
			buffer[n] = '\0';
			std::cout << buffer << std::endl;
		}

		std::string	body = "<h1>Hello from webserv!</h1>";
		std::ostringstream	oss;
		oss << "HTTP/1.1 200 OK\r\n"
			<< "Content-Type: text/html\r\n"
			<< "Content-Length: " << body.size() << "\r\n"
			<< "Connection: close\r\n\r\n"
			<< body;
		std::string	response = oss.str();
		send(client_fd, response.c_str(), response.size(), 0);
		close(client_fd);
	}
	close(server_fd);
	return (0);
}
