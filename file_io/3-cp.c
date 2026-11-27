#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include "main.h"

/**
 * close_fd - Closes a file descriptor and exits on failure
 * @fd: The file descriptor to close
 */
void close_fd(int fd)
{
	if (close(fd) == -1)
	{
		dprintf(STDERR_FILENO, "Error: Can't close fd %d\n", fd);
		exit(100);
	}
}

/**
 * copy_content - Copies the content of one file descriptor to another
 * @fd_from: The source file descriptor
 * @fd_to: The destination file descriptor
 * @from: The name of the source file
 * @to: The name of the destination file
 */
void copy_content(int fd_from, int fd_to, char *from, char *to)
{
	ssize_t r, w;
	char buf[1024];

	r = 1;
	while (r > 0)
	{
		r = read(fd_from, buf, 1024);
		if (r == -1)
		{
			dprintf(STDERR_FILENO, "Error: Can't read from file %s\n", from);
			close_fd(fd_from);
			close_fd(fd_to);
			exit(98);
		}
		if (r > 0)
		{
			w = write(fd_to, buf, r);
			if (w != r)
			{
				dprintf(STDERR_FILENO, "Error: Can't write to %s\n", to);
				close_fd(fd_from);
				close_fd(fd_to);
				exit(99);
			}
		}
	}
}

/**
 * main - Copies the content of a file to another file
 * @argc: The number of arguments
 * @argv: The array of arguments
 *
 * Return: 0 on success
 */
int main(int argc, char *argv[])
{
	int fd_from, fd_to;

	if (argc != 3)
	{
		dprintf(STDERR_FILENO, "Usage: cp file_from file_to\n");
		exit(97);
	}
	fd_from = open(argv[1], O_RDONLY);
	if (fd_from == -1)
	{
		dprintf(STDERR_FILENO, "Error: Can't read from file %s\n", argv[1]);
		exit(98);
	}
	fd_to = open(argv[2], O_CREAT | O_WRONLY | O_TRUNC, 0664);
	if (fd_to == -1)
	{
		dprintf(STDERR_FILENO, "Error: Can't write to %s\n", argv[2]);
		close_fd(fd_from);
		exit(99);
	}
	copy_content(fd_from, fd_to, argv[1], argv[2]);
	close_fd(fd_from);
	close_fd(fd_to);
	return (0);
}
