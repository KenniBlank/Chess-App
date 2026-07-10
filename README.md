# Chess-App
Just another chess application

# Evolution

## Problem 1: The original goal was to include all of chess data into a u64.

- [X] Status

I now find this impossible simply because you would need that many bits just to tell if there is a piece on particular square on the board or not.

Next evolution: use u64 for the board and extra 3 u64 to describe the piece. I implemented this but found a better solution: use 4 x u64, remove the board logic since if there is a piece or not info is just duplicate of which piece in a set square.

```
Chess:
	u64 x 4
	4 bits for each square on the board
	1st bit for color
	2nd, 3rd and 4th bit for piece description
```

While this didn't meet my requirement of being lightweight as it is occupying 32 bytes in memory just for description the position, color and what piece it is, it will have to do for now.

This is subject to change in future when I grow to find faster solution


## Problem 2: Server and Clients

- [ ] Status

2 clients and 1 server

My initial solution was to send a data to-fro server in format:
```
W/B: Char describing which player played first move
Pe4-e5:Pe7-e6 (The idea being that a pair of response in one line)
```
But this will be abolished as I have found better solution. All credits for this to Digital Principles and Its Applications Book that was part of my engineering ciriculum:
```
use u16 to describe a move,
send 2 bytes to server and server sends back T/F to user while that same move to another client, while maintaining a clean record of what was played.

Data Format:
F|F|F|F || T|T|T|T|T|T || S|S|S|S|S|S
4 bits for Flags
6 bits for To Square
6 bits for From Square

2^6 = 64 which can describe all square on the chess board

Exactly 6 bit

Flags:
- 0b0000: Quiet Move
- Double Pawn Push
- King Side Castle
- Queen Side Castle
- Capture
- En Pasant Capture
- Promote to Knight
- ...
- Promote capture Knight
- ...
```


# Bugs and Fixes

## Constructor isn't triggered when using c dynamic mem alloc
Solution:
- use `new`
- The solution I used: remove the need for constructor


# FEN and PNG

## FEN Notation:

> Source: https://www.chess.com/terms/fen-chess#how-does-fen-work

> You start from top left corner which in starting position is Black's Rook.

The first field represents the placement of pieces. It starts describing the content of each square, beginning from the eighth rank and ending with the first. For each rank, squares begin from the first file and go to the eighth.

Lowercase letters describe the black pieces. Just like in PGN, "p" stands for pawn, "r" for rook, "n" for knight, "b" for bishop, "q" for queen, and "k" for king. The same letters are used for the white pieces, but they appear in uppercase. Empty squares are denoted by numbers from one to eight, depending on how many empty squares are between two pieces.

Example:
```FEN
rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w
```
Each line is /

The 'w' after space describes whose turn it is to play