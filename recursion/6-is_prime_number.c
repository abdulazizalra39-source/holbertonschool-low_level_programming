#include "main.h"

/**
 * check_divisor - Checks if n has a divisor starting from i
 * @n: The number to check
 * @i: The current divisor
 *
 * Return: 1 if n is prime, 0 otherwise
 */
int check_divisor(int n, int i)
{
	if (i > n / i)
		return (1);
	if (n % i == 0)
		return (0);
	return (check_divisor(n, i + 1));
}

/**
 * is_prime_number - Checks if a number is a prime number
 * @n: The number to check
 *
 * Return: 1 if n is prime, 0 otherwise
 */
int is_prime_number(int n)
{
	if (n < 2)
		return (0);
	return (check_divisor(n, 2));
}
