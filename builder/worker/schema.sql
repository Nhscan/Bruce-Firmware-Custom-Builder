-- Aggregated usage stats for the custom builder.
-- No raw IPs, user agents or cookies are stored. "visitors" keeps a daily
-- salted hash only, to count uniques.

CREATE TABLE IF NOT EXISTS events (
  day    TEXT    NOT NULL,
  name   TEXT    NOT NULL,
  count  INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (day, name)
);

CREATE TABLE IF NOT EXISTS visitors (
  day  TEXT NOT NULL,
  hash TEXT NOT NULL,
  PRIMARY KEY (day, hash)
);

CREATE TABLE IF NOT EXISTS asns (
  day    TEXT    NOT NULL,
  asn    INTEGER NOT NULL,
  org    TEXT,
  builds INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (day, asn)
);
