/*SPECIFICATION TO BE IMPLEMENTED:

VERSIONE ITALIANA
Scrivere un programma che riceva in input (tramite argv[]) il nome di un file F.
Il file F dovrà essere creato oppure troncato se esistente.
Successivamente il thread dell’applicazione dovrà indefinitamente leggere
linee dallo standard input. Per ogni linea letta dovranno essere
eseguite le seguenti attività:
1) Attivare un thread di nuovo thread che indicheremo come T1 per gestire la
   prima stringa della linea (es. ciao sono topolino -> ciao)
2) T1 provvederà alla gestione della stringa i-esima della linea
   Ogni thread così attivato creerà un ulteriore thread Ti+1 per la gestione della successiva
   stringa, fino all’attivazione al termine della linea.

La gestione delle stringhe di una linea di input prevede che queste siano scritte,
al termine delle operazioni di gestione, in ordine inverso su una nuova (ed unica)
linea del file F.

Come esempio, alla ricezione della linea

cccc bbbb aaaa

dovrà esserci la seguente attivazione di thread

sul file F dovremo avere una nuova linea strutturata così:

aaaa bbbb cccc

Solo dopo che le stringhe di una linea j-esima di input siano state scritte in ordine
inverso, si potranno essere scritte le stringhe di una linea di input j+1-esima.

L’applicazione dovrà gestire il segnale SIGINT (o CTRL C, EVENT nel caso WINAPI)
in modo tale che quando il processo venga colpito esso dovrà riportare sullo standard
output la stringa massima in avere lunghezza massima (in caso più stringhe abbiano
la stessa lunghezza massima si può semplicemente riportare quella inserita per prima
in F) e anche l’intera linea del file F che contiene quella stringa.

In caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni,
l’applicazione dovrà utilizzare non più del 10% della capacità di lavoro della CPU.
*/

#ifdef Posix_compile
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/sem.h>
#include <semaphore.h>
#include <fcntl.h>
#else
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINE 4096
char buffer[MAX_LINE];
char *filename;
pthread_mutex_t file_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t stdin_mutex = PTHREAD_MUTEX_INITIALIZER; //start a tempo di compilazione
pthread_mutex_t printer_mutex = PTHREAD_MUTEX_INITIALIZER;

void printer(int sig) {
   (void)sig;

   FILE *fp = fopen(filename, "r");
   if (!fp) {
      perror("fopen");
      exit(EXIT_FAILURE);
   }

   char line[MAX_LINE];
   char max_word[MAX_LINE] = "";
   char max_line[MAX_LINE] = "";
   size_t max_len = 0;

retry_lock_printer:
   if(pthread_mutex_lock(&printer_mutex) != 0) {
      if(errno == EINTR) goto retry_lock_printer;
      perror("pthread_mutex_lock printer");
      return;
   }

   while (fgets(line, sizeof(line), fp)) {
      char tmp_line[MAX_LINE];
      strcpy(tmp_line, line);
      char *token = strtok(tmp_line, " \n");
      while (token) {
         size_t len = strlen(token);
         if (len > max_len) {
            max_len = len;
            strcpy(max_word, token);
            strcpy(max_line, line);
         }
         token = strtok(NULL, " \n");
      }
   retry_unlock_printer:
      if(pthread_mutex_unlock(&printer_mutex) != 0) {
         if(errno == EINTR) goto retry_unlock_printer;
         perror("pthread_mutex_unlock printer");
      }
   }
   fclose(fp);

   if (max_len > 0) {
      printf("Stringa massima: %s\n", max_word);
      printf("Linea: %s", max_line);
   }

}

void *worker(void *arg) {
   sigset_t set;
   sigfillset(&set);
   sigprocmask(SIG_BLOCK, &set, NULL);

   // gestione della stringa
   char *str = (char*)arg;
   printf("Handling string: %s\n", str);

   // prendo la prima stringa della linea
   char *first_space = strchr(str, ' ');
   if (first_space) {
      *first_space = '\0';
      char *rest_of_line = first_space + 1;
      
      while (*rest_of_line == ' ') rest_of_line++; // Salta eventuali spazi multipli
      
      if (*rest_of_line != '\0') {
         pthread_t t2;
         if (pthread_create(&t2, NULL, worker, (void*)strdup(rest_of_line)) != 0) {
            fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
         }
         pthread_join(t2, NULL);
      }
   } 

   // Scrivi la stringa (in ordine inverso)
retry_lock_file:
   if(pthread_mutex_lock(&file_mutex) != 0) {
      if(errno == EINTR) goto retry_lock_file;
      perror("pthread_mutex_lock file");
      exit(EXIT_FAILURE);
   }

   FILE *fp = fopen(filename, "a");
   if (!fp) {
      perror("fopen");
      exit(EXIT_FAILURE);
   }
   if(!first_space) fprintf(fp, "\n"); // se è l'ultima stringa, va a capo
   fprintf(fp, "%s ", str);
   fclose(fp);

retry_unlock_file:   
   if(pthread_mutex_unlock(&file_mutex) != 0) {
      if(errno == EINTR) goto retry_unlock_file;
      perror("pthread_mutex_unlock file");
      exit(EXIT_FAILURE);
   }

   free(str);
   return NULL;
}

int main(int argc, char** argv){
   if(argc != 2) {
      printf("Usage: %s file\n", argv[0]);
      exit(EXIT_FAILURE);
   }

   filename = argv[1];

   //crea o tronca il file
   int fd = open(filename, O_RDWR | O_CREAT | O_TRUNC, 0644);
   if(fd == -1) {
      fprintf(stderr, "open error on %s: %s\n", argv[1], strerror(errno));
      exit(EXIT_FAILURE);
   }
   close(fd);

   signal(SIGINT,printer);

   while(1) {  
retry_lock_stdin:
      if(pthread_mutex_lock(&stdin_mutex) != 0) {
         if(errno == EINTR) goto retry_lock_stdin;
         perror("pthread_mutex_lock stdin");
         exit(EXIT_FAILURE);
      }

      if (fgets(buffer, sizeof(buffer), stdin) != NULL) {

         buffer[strcspn(buffer, "\n")] = '\0';
         if (feof(stdin)) {
            break;
         }

         printf("[Thread Main]: Read line: %s\n", buffer);
         fflush(stdout);

retry_unlock_stdin:         
         if(pthread_mutex_unlock(&stdin_mutex) != 0) {
            if(errno == EINTR) goto retry_unlock_stdin;
            perror("pthread_mutex_unlock stdin");
            exit(EXIT_FAILURE);
         }   
         
         // crea il thread T1 per gestire la prima stringa della linea
         pthread_t t1;
         if (pthread_create(&t1, NULL, worker, (void*)strdup(buffer)) != 0) {
            fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
         }

      } else {
retry_unlock_stdin:         
         if(pthread_mutex_unlock(&stdin_mutex) != 0) {
            if(errno == EINTR) goto retry_unlock_stdin;
            perror("pthread_mutex_unlock stdin");
            exit(EXIT_FAILURE);
         }
         
         if (errno != 0) {
            fprintf(stderr, "fgets error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
         }
         //reduce CPU usage
         usleep(100000); // 100ms
         continue;
      }
   }
	return 0;
}

