## ADDED Requirements

### Requirement: Status Endpoint Reports Secure Fetch Headroom Waits

`GET /status` SHALL report, since boot, how many secure fetches had to wait for internal-RAM headroom before starting and how many of those were given up. These counts SHALL be read from already-held state, with no new network or device queries.

#### Scenario: No fetch ever waited

- **WHEN** no secure fetch has waited for headroom since boot
- **THEN** `/status` reports a waited count of 0 and a gave-up count of 0

#### Scenario: A fetch waited and then started

- **WHEN** a secure fetch waited for headroom and then started
- **THEN** the waited count increases by 1 and the gave-up count does not change

#### Scenario: A fetch was given up

- **WHEN** a secure fetch is given up because headroom did not return in time
- **THEN** both the waited count and the gave-up count increase by 1
