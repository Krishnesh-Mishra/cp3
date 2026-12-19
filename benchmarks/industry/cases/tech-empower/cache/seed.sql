-- TechEmpower FrameworkBenchmarks seed for PostgreSQL (this case).
--
-- Tables (unquoted identifiers fold to lowercase in PostgreSQL):
--   world(id, randomnumber)  -- 10,000 rows, ids 1..10000
--   fortune(id, message)     -- the 12 standard fortunes
--
-- Applied by runner.py inside its throwaway container:
--   docker exec <container> psql -U postgres -d helloworld -f /tmp/seed.sql
-- Re-running it recreates both tables from scratch.

DROP TABLE IF EXISTS fortune;
DROP TABLE IF EXISTS world;

CREATE TABLE world (
  id SERIAL PRIMARY KEY,
  randomNumber INT NOT NULL DEFAULT 0
);

INSERT INTO world (id, randomNumber)
SELECT g, floor(random() * 10000) + 1
FROM generate_series(1, 10000) AS g;

CREATE TABLE fortune (
  id SERIAL PRIMARY KEY,
  message VARCHAR(2048) NOT NULL
);

INSERT INTO fortune (id, message) VALUES
  (1, 'fortune: No such file or directory'),
  (2, 'A computer scientist is someone who fixes things that aren''t broken.'),
  (3, 'Elapsed time is a waste of time when you are having fun.'),
  (4, 'Programming spreads joy everywhere.'),
  (5, 'A common mistake that people make when trying to design something completely foolproof is to underestimate the ingenuity of complete fools.'),
  (6, 'Nothing is more difficult to predict than the random numbers in a FOREACH loop.'),
  (7, 'This fortune intentionally left blank.'),
  (8, 'A linguist is someone who can jump from language to language without saying ''Ouch''.'),
  (9, 'None of us is as dumb as all of us.'),
  (10, 'A C++ programmer is not necessarily a C++ programmer.'),
  (11, 'Don''t worry, the answer 42 is correct.'),
  (12, 'sorrow was like a canyon, and sorrow was like this canyon, then was like this canyon, and now I am standing inside this canyon.');
