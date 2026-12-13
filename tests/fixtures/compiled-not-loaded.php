<?php

namespace Fixtures;

echo "the file ran\n";

function ring(int $times): string
{
    if ($times > 1) {
        return 'ding dong';
    }

    return 'ding';
}

final class Bell
{
    public function ring(int $times): string
    {
        return $times > 1 ? 'ding dong' : 'ding';
    }
}
