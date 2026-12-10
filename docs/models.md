
Constrains that every entry must have a group that exists
$$
\forall e \in E,\ \exists g \in G : e.\mathrm{ipGroup} = g.\mathrm{id}
$$

Constrains that ids must be unique
$$
\forall g_1,g_2 \in G, g_1.id=g_2.id\implies g_1=g_2
$$


Let $N$ be the number of columns and $C_i$ is a column, let $i$ be a row within a column
$$
\operatorname{rows}(C_i)=N
$$
$$
\operatorname{idMap}[\operatorname{id}(i)] = i
$$


Let a valid position in the database $N$ rows be $P_N$ so that:
$$
P_N = \{0,1,2,...,N-1\}
$$

the that a database structre can be defined as $S=(N,v,C,I)$ where $N$ is a row count
$v$ is the next ID allocation, $C$ is a sequence of columns and $I$ is a id map

$$
\forall c \in C, \operatorname{rows}(c) = N
$$
$$
\forall p \in P_N, I[C_{id} [p]] = p
$$
