#include "main.h"

/**
 * find_sqrt - Searches for the natural square root of n
 * @n: The number
 * @i: The current candidate
 *
 * Return: The natural square root of n, or -1 if none
 */
int find_sqrt(int n, int i)
{
	if (i > n / i)
		return (-1);
	if (i * i == n)
		return (i);
	return (find_sqrt(n, i + 1));
}

/**
 * _sqrt_recursion - Returns the natural square root of a number
 * @n: The number
 *
 * Return: The natural square root of n, or -1 if none
 */
int _sqrt_recursion(int n)
{
	if (n < 0)
		return (-1);
	if (n < 2)
		return (n);
	return (find_sqrt(n, 1));
}
