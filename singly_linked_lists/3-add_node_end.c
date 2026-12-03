#include <stdlib.h>
#include "lists.h"

/**
 * new_node_end - creates a node holding a copy of a string
 * @str: string to copy
 *
 * Return: the new node, or NULL on failure
 */
static list_t *new_node_end(const char *str)
{
	list_t *node;
	unsigned int len = 0, i;

	if (str == NULL)
		return (NULL);
	while (str[len] != '\0')
		len++;
	node = malloc(sizeof(list_t));
	if (node == NULL)
		return (NULL);
	node->str = malloc(len + 1);
	if (node->str == NULL)
	{
		free(node);
		return (NULL);
	}
	for (i = 0; i <= len; i++)
		node->str[i] = str[i];
	node->len = len;
	node->next = NULL;
	return (node);
}

/**
 * add_node_end - adds a new node at the end of a list_t list
 * @head: address of the pointer to the head of the list
 * @str: string to duplicate into the new node
 *
 * Return: the address of the new element, or NULL if it failed
 */
list_t *add_node_end(list_t **head, const char *str)
{
	list_t *node, *last;

	if (head == NULL)
		return (NULL);
	node = new_node_end(str);
	if (node == NULL)
		return (NULL);
	if (*head == NULL)
	{
		*head = node;
		return (node);
	}
	last = *head;
	while (last->next != NULL)
		last = last->next;
	last->next = node;
	return (node);
}
