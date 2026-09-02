#!/bin/python3
for i in range(8, 0, -1):
	a = 'a'
	print(i, end="\t")
	for char in range(8):
		print(chr(ord(a) + char) + str(i), end="\t");
	print()

print(end="\t")
for i in range(ord('a'), ord('i'), 1):
	print(chr(i), end="\t")

print()