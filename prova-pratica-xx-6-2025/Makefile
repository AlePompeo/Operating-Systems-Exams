all:
	@echo "use either 'make posix' or 'make winapi' depending on the technology you are using for developing the program"

posix:
	@gcc prog1.c -o prog -lpthread -DPosix_compile -Wall -Wextra -Werror -pedantic 

winapi:
	@winegcc prog.c -o prog 
